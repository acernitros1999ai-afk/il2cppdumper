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

#define MAX_META_SIZE (64 * 1024 * 1024)

static void *dump_thread(void *arg) {
    (void)arg;
    LOGI("dump_thread start");

    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) { LOGE("fopen maps failed"); return NULL; }

    char line[512];
    const char *needle = "mscorlib";
    size_t needle_len = strlen(needle);
    int found = 0;

    while (fgets(line, sizeof(line), maps)) {
        unsigned long start, end;
        char perms[8];
        if (sscanf(line, "%lx-%lx %7s", &start, &end, perms) != 3) continue;
        if (strncmp(perms, "rw-p", 4) != 0) continue;
        size_t len = end - start;
        if (len < needle_len || len > MAX_META_SIZE) continue;

        void *hit = memmem((void *)start, len, needle, needle_len);
        if (hit) {
            found = 1;
            LOGI("'mscorlib' found in region %lx-%lx (size %zu, offset %zu)",
                 start, end, len, (size_t)((uint8_t*)hit - (uint8_t *)start));

            // Stampa i primi 64 byte della regione per capire l'header
            char hex[256] = {0};
            char *p = hex;
            for (int i = 0; i < 64 && i < len; i++) {
                p += sprintf(p, "%02X ", ((uint8_t *)start)[i]);
            }
            LOGI("Region header (first 64 bytes): %s", hex);

            // Cerchiamo anche il magic Unity in questa regione
            uint8_t unity_magic[4] = {0xAF, 0x1B, 0xB1, 0xFA};
            void *magic_hit = memmem((void *)start, len, unity_magic, 4);
            if (magic_hit) {
                LOGI("Unity magic found at offset %zu in this region!", (size_t)((uint8_t*)magic_hit - (uint8_t *)start));
            } else {
                LOGI("Unity magic not found in this region.");
            }
        }
    }
    fclose(maps);

    if (!found) { LOGE("'mscorlib' not found in memory"); }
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
