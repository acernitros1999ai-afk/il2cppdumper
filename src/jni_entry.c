// language: C, target: Android arm64, NDK r25b
// scansiona la memoria del processo cercando il magic Unity AF 1B B1 FA
// e scrive il blocco trovato su file. Protetto contro SIGBUS/SIGSEGV.

#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/mman.h>
#include <android/log.h>
#include <setjmp.h>
#include <signal.h>

#define TAG "MemDump"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static const uint8_t MAGIC[4] = {0xAF, 0x1B, 0xB1, 0xFA};
#define MAX_META_SIZE (64 * 1024 * 1024)

static sigjmp_buf jump_buffer;
static volatile sig_atomic_t in_scan = 0;

static void segv_handler(int sig) {
    if (in_scan) {
        in_scan = 0;
        siglongjmp(jump_buffer, 1);
    }
    // se non siamo in scan, lasciamo gestire al default (crash)
    signal(sig, SIG_DFL);
    raise(sig);
}

static void *dump_thread(void *arg) {
    (void)arg;
    LOGI("dump_thread start");

    // Installa i gestori per SIGBUS e SIGSEGV
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = segv_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_NODEFER;
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGSEGV, &sa, NULL);

    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) { LOGE("fopen maps failed"); return NULL; }

    char line[512];
    uint8_t *found = NULL;
    size_t found_len = 0;

    while (fgets(line, sizeof(line), maps)) {
        unsigned long start, end;
        char perms[8];
        if (sscanf(line, "%lx-%lx %7s", &start, &end, perms) != 3) continue;
        if (perms[0] != 'r') continue;
        size_t len = end - start;
        if (len < 4 || len > MAX_META_SIZE) continue;

        if (sigsetjmp(jump_buffer, 1) == 0) {
            in_scan = 1;
            uint8_t *p = (uint8_t *)start;
            for (size_t i = 0; i + 4 <= len; i++) {
                if (p[i] == MAGIC[0] && p[i+1] == MAGIC[1] &&
                    p[i+2] == MAGIC[2] && p[i+3] == MAGIC[3]) {
                    found = p + i;
                    found_len = len - i;
                    LOGI("magic found at %p (region %lx-%lx, off %zu, avail %zu)",
                         found, start, end, i, found_len);
                    in_scan = 0;
                    break;
                }
            }
            in_scan = 0;
        } else {
            LOGI("skipped region %lx-%lx (SIGBUS/SIGSEGV)", start, end);
        }
        if (found) break;
    }
    fclose(maps);

    if (!found) { LOGE("magic not found in memory"); return NULL; }

    size_t write_len = found_len;
    if (write_len > MAX_META_SIZE) write_len = MAX_META_SIZE;

    const char *path1 = "/data/user/0/com.playgilla.gilla/files/il2cpp_dump/global-metadata.dat";
    const char *path2 = "/sdcard/il2cpp_dump/global-metadata.dat";

    system("mkdir -p /data/user/0/com.playgilla.gilla/files/il2cpp_dump");
    system("mkdir -p /sdcard/il2cpp_dump");

    int fd = open(path1, O_WRONLY | O_CREAT | O_TRUNC, 0660);
    if (fd >= 0) {
        ssize_t w = write(fd, found, write_len);
        close(fd);
        LOGI("wrote %zd bytes to %s", w, path1);
    } else { LOGE("open %s failed", path1); }

    fd = open(path2, O_WRONLY | O_CREAT | O_TRUNC, 0660);
    if (fd >= 0) {
        ssize_t w = write(fd, found, write_len);
        close(fd);
        LOGI("wrote %zd bytes to %s", w, path2);
    } else { LOGE("open %s failed", path2); }

    LOGI("dump done, len=%zu", write_len);
    return NULL;
}

__attribute__((constructor))
static void on_load(void) {
    LOGI("constructor entry");
    pthread_t t;
    if (pthread_create(&t, NULL, dump_thread, NULL) == 0) {
        pthread_detach(t);
        LOGI("dump thread spawned");
    }
}

JNIEXPORT jint JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)vm; (void)reserved;
    LOGI("JNI_OnLoad");
    return JNI_VERSION_1_6;
}
