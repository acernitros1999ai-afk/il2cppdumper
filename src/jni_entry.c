// language: C, target: Android arm64, NDK r25b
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

#define TAG "MemDump"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static const uint8_t MAGIC_UNITY[4] = {0xAF, 0x1B, 0xB1, 0xFA};
static const char MAGIC_GMW[] = "GMW1";
#define MAX_META_SIZE (64 * 1024 * 1024)

static void *dump_thread(void *arg) {
    (void)arg;
    LOGI("dump_thread start");

    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) { LOGE("fopen maps failed"); return NULL; }

    char line[512];
    uint8_t *found = NULL;
    size_t found_len = 0;

    while (fgets(line, sizeof(line), maps)) {
        unsigned long start, end;
        char perms[8];
        if (sscanf(line, "%lx-%lx %7s", &start, &end, perms) != 3) continue;
        // Cerchiamo solo in rw-p per evitare SIGBUS
        if (strncmp(perms, "rw-p", 4) != 0) continue;
        size_t len = end - start;
        if (len < 4 || len > MAX_META_SIZE) continue;

        // 1. Cerchiamo il magic Unity classico
        void *hit = memmem((void *)start, len, MAGIC_UNITY, 4);
        if (hit) {
            found = (uint8_t *)hit;
            found_len = len - (found - (uint8_t *)start);
            LOGI("UNITY MAGIC found at %p (region %lx-%lx, avail %zu)", found, start, end, found_len);
            break; // Trovato!
        }

        // 2. Cerchiamo il magic GMW1 (nel caso sia in chiaro col wrapper)
        hit = memmem((void *)start, len, MAGIC_GMW, 4);
        if (hit) {
            found = (uint8_t *)hit;
            found_len = len - (found - (uint8_t *)start);
            LOGI("GMW1 MAGIC found at %p (region %lx-%lx, avail %zu)", found, start, end, found_len);
            break; // Trovato!
        }
    }
    fclose(maps);

    if (!found) { LOGE("Magic not found in memory"); return NULL; }

    size_t write_len = found_len;
    if (write_len > MAX_META_SIZE) write_len = MAX_META_SIZE;

    const char *path1 = "/data/user/0/com.playgilla.gilla/files/il2cpp_dump/global-metadata.dat";
    const char *path2 = "/sdcard/Android/data/com.playgilla.gilla/files/il2cpp_dump/global-metadata.dat";

    system("mkdir -p /data/user/0/com.playgilla.gilla/files/il2cpp_dump");
    system("mkdir -p /sdcard/Android/data/com.playgilla.gilla/files/il2cpp_dump");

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
