package com.libfastpalette.bench;

public final class FastPaletteJNI {
    public static final int FP_FLAG_L1_PCA        = 1 << 4;
    public static final int FP_FLAG_DIN99D        = 1 << 5;
    public static final int FP_FLAG_PARALLEL_JPEG = 1 << 6;
    public static final int FP_FLAG_DEFAULT_FAST  = FP_FLAG_L1_PCA | FP_FLAG_DIN99D;

    static {
        System.loadLibrary("fpbench_jni");
    }

    public static native String nativeVersion();
    public static native int[] nativeQuantizeEncoded(byte[] data, int maxColors, int flags);
    public static native void nativeShutdownPool();
}
