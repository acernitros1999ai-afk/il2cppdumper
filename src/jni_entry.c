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
    const char *needle = "mscorlib"; // Stringa base di Unity/IL2CPP
    size_t needle_len = strlen(needle);
    int found_count = 0;

    while (fgets(line, sizeof(line), maps)) {
        unsigned long start, end;
        char perms[8];
        if (sscanf(line, "%lx-%lx %7s", &start, &end, perms) != 3) continue;
        if (perms[0] != 'r') continue; // Cerchiamo in tutte le regioni leggibili (r--)
        size_t len = end - start;
        if (len < needle_len || len > MAX_META_SIZE) continue;

        void *hit = memmem((void *)start, len, needle, needle_len);
        if (hit) {
            found_count++;
            LOGI("String '%s' found at %p (region %lx-%lx, offset %zu)",
                 needle, hit, start, end, (size_t)((uint8_t*)hit - (uint8_t *)start));
        }
    }
    fclose(maps);

    if (found_count == 0) {
        LOGE("String '%s' not found in memory", needle);
    } else {
        LOGI("Found %d occurrences of '%s'", found_count, needle);
    }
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
