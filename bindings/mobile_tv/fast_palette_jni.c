/*
 * Android NDK JNI bridge scaffold for libfastpalette.
 * Link with libfastpalette_static in Android CMakeLists.txt.
 */
#include <jni.h>
#include "fast_palette.h"

JNIEXPORT jintArray JNICALL
Java_dev_fastpalette_FastPaletteNative_extractEncodedArgb(
    JNIEnv* env,
    jclass clazz,
    jbyteArray encodedBytes,
    jint maxColors,
    jint flags) {
  (void)clazz;
  if (!encodedBytes || maxColors <= 0) return NULL;
  jsize len = (*env)->GetArrayLength(env, encodedBytes);
  jbyte* ptr = (*env)->GetByteArrayElements(env, encodedBytes, NULL);
  if (!ptr) return NULL;

  uint32_t k = (uint32_t)maxColors;
  if (k > FP_MAX_COLORS) k = FP_MAX_COLORS;

  FpColor colors[FP_MAX_COLORS];
  uint32_t count = 0;
  FpImageInfo info;
  int32_t rc = fp_quantize_encoded(
      (const uint8_t*)ptr, (size_t)len, k, (uint32_t)flags, colors, &count, &info);
  (*env)->ReleaseByteArrayElements(env, encodedBytes, ptr, JNI_ABORT);

  if (rc != FP_OK) return NULL;

  /* Pack [argb0, pop0, argb1, pop1, ...] for zero-allocation Kotlin decoding */
  jintArray out = (*env)->NewIntArray(env, (jsize)(count * 2u));
  if (!out) return NULL;
  jint tmp[FP_MAX_COLORS * 2u];
  for (uint32_t i = 0; i < count; ++i) {
    tmp[i * 2u] = (jint)colors[i].argb;
    tmp[i * 2u + 1u] = (jint)colors[i].population;
  }
  (*env)->SetIntArrayRegion(env, out, 0, (jsize)(count * 2u), tmp);
  return out;
}
