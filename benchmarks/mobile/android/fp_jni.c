#include <jni.h>
#include <stdlib.h>
#include <string.h>
#include "fast_palette.h"

JNIEXPORT jstring JNICALL
Java_com_libfastpalette_bench_FastPaletteJNI_nativeVersion(JNIEnv *env, jclass cls) {
    (void)cls;
    return (*env)->NewStringUTF(env, fp_version());
}

JNIEXPORT jintArray JNICALL
Java_com_libfastpalette_bench_FastPaletteJNI_nativeQuantizeEncoded(
    JNIEnv *env, jclass cls, jbyteArray jdata, jint maxColors, jint flags) {
    (void)cls;
    if (!jdata) return NULL;
    jsize len = (*env)->GetArrayLength(env, jdata);
    jbyte *bytes = (*env)->GetByteArrayElements(env, jdata, NULL);
    if (!bytes) return NULL;

    uint32_t k = maxColors < 1 ? 1u : (maxColors > 256 ? 256u : (uint32_t)maxColors);
    FpColor colors[256];
    uint32_t count = 0;
    FpImageInfo info;
    memset(&info, 0, sizeof(info));

    int32_t rc = fp_quantize_encoded((const uint8_t *)bytes, (size_t)len,
                                     k, (uint32_t)flags, colors, &count, &info);
    (*env)->ReleaseByteArrayElements(env, jdata, bytes, JNI_ABORT);

    int out_len = 6 + (rc == FP_OK ? (int)count * 2 : 0);
    jint *buf = (jint *)malloc((size_t)out_len * sizeof(jint));
    if (!buf) return NULL;
    buf[0] = (jint)rc;
    buf[1] = (jint)info.width;
    buf[2] = (jint)info.height;
    buf[3] = (jint)info.sampled_pixels;
    buf[4] = (jint)info.format;
    buf[5] = (jint)(rc == FP_OK ? count : 0u);
    if (rc == FP_OK) {
        for (uint32_t i = 0; i < count; i++) {
            buf[6 + (int)i * 2] = (jint)colors[i].argb;
            buf[6 + (int)i * 2 + 1] = (jint)colors[i].population;
        }
    }
    jintArray out = (*env)->NewIntArray(env, out_len);
    if (out) (*env)->SetIntArrayRegion(env, out, 0, out_len, buf);
    free(buf);
    return out;
}

JNIEXPORT void JNICALL
Java_com_libfastpalette_bench_FastPaletteJNI_nativeShutdownPool(JNIEnv *env, jclass cls) {
    (void)env;
    (void)cls;
    fp_jpeg_pool_shutdown();
}
