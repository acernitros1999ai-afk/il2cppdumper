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
    const char *needle = "UnityEngine"; // Cerchiamo una stringa tipica del metadata
    size_t needle_len = strlen(needle);
    uint8_t *found = NULL;
    size_t found_len = 0;

    while (fgets(line, sizeof(line), maps)) {
        unsigned long start, end;
        char perms[8];
        if (sscanf(line, "%lx-%lx %7s", &start, &end, perms) != 3) continue;
        if (strncmp(perms, "rw-p", 4) != 0) continue;
        size_t len = end - start;
        if (len < needle_len || len > MAX_META_SIZE) continue;

        void *hit = memmem((void *)start, len, needle, needle_len);
        if (hit) {
            found = (uint8_t *)hit;
            // Per ora troviamo la stringa, non dumpiamo (potrebbe essere un falso positivo)
            LOGI("String '%s' found at %p (region %lx-%lx, offset %zu)",
                 needle, found, start, end, (size_t)(found - (uint8_t *)start));
            // Non facciamo break, così vediamo quante occorrenze ci sono
        }
    }
    fclose(maps);

    if (!found) {
        LOGE("String '%s' not found in memory", needle);
        return NULL;
    }

    LOGI("Search completed");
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
