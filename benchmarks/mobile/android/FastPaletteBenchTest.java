package com.libfastpalette.bench.test;

import android.content.Context;
import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.os.Build;
import android.util.Log;

import androidx.palette.graphics.Palette;
import androidx.test.platform.app.InstrumentationRegistry;

import com.libfastpalette.bench.FastPaletteJNI;

import org.junit.Assert;
import org.junit.Test;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Locale;

public class FastPaletteBenchTest {
    private static final String TAG = "FP_BENCH";

    private static byte[] readAsset(AssetManager am, String name) throws Exception {
        try (InputStream is = am.open(name);
             ByteArrayOutputStream bos = new ByteArrayOutputStream()) {
            byte[] buf = new byte[65536];
            int n;
            while ((n = is.read(buf)) > 0) bos.write(buf, 0, n);
            return bos.toByteArray();
        }
    }

    private static String sha256Hex(byte[] data) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        byte[] d = md.digest(data);
        StringBuilder sb = new StringBuilder(64);
        for (byte b : d) sb.append(String.format(Locale.US, "%02x", b & 0xFF));
        return sb.toString();
    }

    private static String jsonEscape(String s) {
        if (s == null) return "";
        return s.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", " ");
    }

    private static String formatHexList(int[] argbs, int count) {
        StringBuilder sb = new StringBuilder("[");
        for (int i = 0; i < count; i++) {
            if (i > 0) sb.append(",");
            int c = argbs[i];
            sb.append(String.format(Locale.US, "\"#%02x%02x%02x\"",
                (c >>> 16) & 0xFF, (c >>> 8) & 0xFF, c & 0xFF));
        }
        sb.append("]");
        return sb.toString();
    }

    private static String formatSamples(double[] arr) {
        StringBuilder sb = new StringBuilder("[");
        for (int i = 0; i < arr.length; i++) {
            if (i > 0) sb.append(",");
            sb.append(String.format(Locale.US, "%.4f", arr[i]));
        }
        sb.append("]");
        return sb.toString();
    }

    private static double median(double[] arr) {
        double[] c = Arrays.copyOf(arr, arr.length);
        Arrays.sort(c);
        int n = c.length;
        return (n % 2 == 1) ? c[n / 2] : 0.5 * (c[n / 2 - 1] + c[n / 2]);
    }

    private static int[] extractAndroidXPalette(Bitmap bmp) {
        Palette p = Palette.from(bmp).maximumColorCount(16).generate();
        List<Palette.Swatch> sw = new ArrayList<>(p.getSwatches());
        Collections.sort(sw, new Comparator<Palette.Swatch>() {
            @Override
            public int compare(Palette.Swatch a, Palette.Swatch b) {
                return Integer.compare(b.getPopulation(), a.getPopulation());
            }
        });
        int n = Math.min(16, sw.size());
        int[] out = new int[n];
        for (int i = 0; i < n; i++) out[i] = sw.get(i).getRgb();
        return out;
    }

    private static Bitmap decodeSubsampled(byte[] data, int targetMaxDim) {
        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(data, 0, data.length, bounds);
        int maxDim = Math.max(bounds.outWidth, bounds.outHeight);
        int sample = 1;
        while (maxDim / (sample * 2) >= targetMaxDim) sample *= 2;
        BitmapFactory.Options opts = new BitmapFactory.Options();
        opts.inSampleSize = sample;
        opts.inPreferredConfig = Bitmap.Config.ARGB_8888;
        return BitmapFactory.decodeByteArray(data, 0, data.length, opts);
    }

    @Test
    public void runPhysicalAndroidBenchmark() throws Exception {
        Context testCtx = InstrumentationRegistry.getInstrumentation().getContext();
        AssetManager am = testCtx.getAssets();

        String fpVer = FastPaletteJNI.nativeVersion();
        int[] sizes = {256, 512, 1024, 1920, 3840};
        String[] fmts = {"base", "prog", "png"};

        String socModel = Build.VERSION.SDK_INT >= 31 ? Build.SOC_MODEL : "unknown";
        String socManuf = Build.VERSION.SDK_INT >= 31 ? Build.SOC_MANUFACTURER : "unknown";

        StringBuilder json = new StringBuilder(131072);
        json.append("{\n");
        json.append("  \"host\": {\n");
        json.append("    \"platform\": \"Android\",\n");
        json.append("    \"manufacturer\": \"").append(jsonEscape(Build.MANUFACTURER)).append("\",\n");
        json.append("    \"model\": \"").append(jsonEscape(Build.MODEL)).append("\",\n");
        json.append("    \"device\": \"").append(jsonEscape(Build.DEVICE)).append("\",\n");
        json.append("    \"hardware\": \"").append(jsonEscape(Build.HARDWARE)).append("\",\n");
        json.append("    \"soc_manufacturer\": \"").append(jsonEscape(socManuf)).append("\",\n");
        json.append("    \"soc_model\": \"").append(jsonEscape(socModel)).append("\",\n");
        json.append("    \"android_release\": \"").append(jsonEscape(Build.VERSION.RELEASE)).append("\",\n");
        json.append("    \"sdk_int\": ").append(Build.VERSION.SDK_INT).append(",\n");
        json.append("    \"abis\": \"").append(jsonEscape(Arrays.toString(Build.SUPPORTED_ABIS))).append("\",\n");
        json.append("    \"logical_cores\": ").append(Runtime.getRuntime().availableProcessors()).append(",\n");
        json.append("    \"libfastpalette\": \"").append(jsonEscape(fpVer)).append("\",\n");
        json.append("    \"androidx_palette\": \"1.0.0\"\n");
        json.append("  },\n");

        int syncdcChecked = 0;
        int syncdcExact = 0;
        StringBuilder casesJson = new StringBuilder();
        boolean firstCase = true;

        for (int sz : sizes) {
            for (String fmt : fmts) {
                String fname = fmt.equals("base") ? ("s01_tokyo_" + sz + "_base_q75.jpg")
                    : fmt.equals("prog") ? ("s01_tokyo_" + sz + "_prog_q85.jpg")
                    : ("s01_tokyo_" + sz + ".png");
                byte[] data = readAsset(am, "bench_sizes/" + fname);
                String sha = sha256Hex(data);

                int warmup = 3;
                int runs = 15;
                int slowRuns = (sz >= 1920) ? 7 : 15;

                // 1. libfastpalette T=1
                int[] resT1 = null;
                for (int w = 0; w < warmup; w++) {
                    FastPaletteJNI.nativeQuantizeEncoded(data, 16, FastPaletteJNI.FP_FLAG_DEFAULT_FAST);
                }
                double[] t1Ms = new double[runs];
                for (int r = 0; r < runs; r++) {
                    long t0 = System.nanoTime();
                    resT1 = FastPaletteJNI.nativeQuantizeEncoded(data, 16, FastPaletteJNI.FP_FLAG_DEFAULT_FAST);
                    t1Ms[r] = (System.nanoTime() - t0) / 1e6;
                }
                Assert.assertNotNull(resT1);
                Assert.assertEquals("fp_t1 failed on " + fname, 0, resT1[0]);

                // 2. libfastpalette T=4 SyncDC
                int[] resT4 = null;
                for (int w = 0; w < warmup; w++) {
                    FastPaletteJNI.nativeQuantizeEncoded(data, 16,
                        FastPaletteJNI.FP_FLAG_DEFAULT_FAST | FastPaletteJNI.FP_FLAG_PARALLEL_JPEG);
                }
                double[] t4Ms = new double[runs];
                for (int r = 0; r < runs; r++) {
                    long t0 = System.nanoTime();
                    resT4 = FastPaletteJNI.nativeQuantizeEncoded(data, 16,
                        FastPaletteJNI.FP_FLAG_DEFAULT_FAST | FastPaletteJNI.FP_FLAG_PARALLEL_JPEG);
                    t4Ms[r] = (System.nanoTime() - t0) / 1e6;
                }
                Assert.assertNotNull(resT4);
                Assert.assertEquals("fp_t4 failed on " + fname, 0, resT4[0]);

                // Verify bit-exact palette equality between T=1 and T=4 SyncDC!
                if (fmt.equals("base")) {
                    syncdcChecked++;
                    boolean eq = (resT1[5] == resT4[5]);
                    for (int i = 0; eq && i < resT1[5] * 2; i++) {
                        if (resT1[6 + i] != resT4[6 + i]) eq = false;
                    }
                    Assert.assertTrue("SyncDC T=4 mismatch vs T=1 on " + fname, eq);
                    if (eq) syncdcExact++;
                }

                // 3. Android BitmapFactory inSampleSize(~112px) + androidx.palette.graphics.Palette
                int[] palSub = new int[0];
                for (int w = 0; w < warmup; w++) {
                    Bitmap b = decodeSubsampled(data, 112);
                    extractAndroidXPalette(b);
                    b.recycle();
                }
                double[] subMs = new double[runs];
                for (int r = 0; r < runs; r++) {
                    long t0 = System.nanoTime();
                    Bitmap b = decodeSubsampled(data, 112);
                    int[] p = extractAndroidXPalette(b);
                    b.recycle();
                    subMs[r] = (System.nanoTime() - t0) / 1e6;
                    if (r == runs - 1) palSub = p;
                }

                // 4. Android BitmapFactory full decode + androidx.palette.graphics.Palette
                int[] palFull = new int[0];
                for (int w = 0; w < 2; w++) {
                    Bitmap b = BitmapFactory.decodeByteArray(data, 0, data.length);
                    extractAndroidXPalette(b);
                    b.recycle();
                }
                double[] fullMs = new double[slowRuns];
                for (int r = 0; r < slowRuns; r++) {
                    long t0 = System.nanoTime();
                    Bitmap b = BitmapFactory.decodeByteArray(data, 0, data.length);
                    int[] p = extractAndroidXPalette(b);
                    b.recycle();
                    fullMs[r] = (System.nanoTime() - t0) / 1e6;
                    if (r == slowRuns - 1) palFull = p;
                }

                int cnt1 = resT1[5];
                int[] pal1 = new int[cnt1];
                for (int i = 0; i < cnt1; i++) pal1[i] = resT1[6 + i * 2];
                int cnt4 = resT4[5];
                int[] pal4 = new int[cnt4];
                for (int i = 0; i < cnt4; i++) pal4[i] = resT4[6 + i * 2];

                if (!firstCase) casesJson.append(",\n");
                firstCase = false;
                casesJson.append(String.format(Locale.US,
                    "    {\"size\": %d, \"fmt\": \"%s\", \"file\": \"%s\", \"bytes\": %d, \"sha256\": \"%s\", \"fp_t4_format\": %d, \"methods\": {\n"
                    + "      \"fp_t1\": {\"median_ms\": %.4f, \"samples_ms\": %s, \"palette_hex\": %s},\n"
                    + "      \"fp_t4\": {\"median_ms\": %.4f, \"samples_ms\": %s, \"palette_hex\": %s},\n"
                    + "      \"android_subsampled_palette\": {\"median_ms\": %.4f, \"samples_ms\": %s, \"palette_hex\": %s},\n"
                    + "      \"android_full_palette\": {\"median_ms\": %.4f, \"samples_ms\": %s, \"palette_hex\": %s}\n"
                    + "    }}",
                    sz, fmt, fname, data.length, sha, resT4[4],
                    median(t1Ms), formatSamples(t1Ms), formatHexList(pal1, cnt1),
                    median(t4Ms), formatSamples(t4Ms), formatHexList(pal4, cnt4),
                    median(subMs), formatSamples(subMs), formatHexList(palSub, palSub.length),
                    median(fullMs), formatSamples(fullMs), formatHexList(palFull, palFull.length)
                ));
            }
        }

        FastPaletteJNI.nativeShutdownPool();

        json.append("  \"syncdc_exact_passes\": ").append(syncdcExact).append(",\n");
        json.append("  \"syncdc_checked\": ").append(syncdcChecked).append(",\n");
        json.append("  \"cases\": [\n").append(casesJson).append("\n  ]\n}\n");

        String outStr = json.toString();

        // Save to external files dir if writable
        try {
            File dir = testCtx.getExternalFilesDir(null);
            if (dir != null) {
                File f = new File(dir, "fp_android_bench.json");
                try (FileOutputStream fos = new FileOutputStream(f)) {
                    fos.write(outStr.getBytes(StandardCharsets.UTF_8));
                }
            }
        } catch (Throwable ignored) {}

        // Emit complete JSON to logcat in safe 2000-char chunks (always captured by Firebase Test Lab)
        Log.i(TAG, "FP_BENCH_JSON_BEGIN");
        for (int i = 0; i < outStr.length(); i += 2000) {
            Log.i(TAG, outStr.substring(i, Math.min(outStr.length(), i + 2000)));
        }
        Log.i(TAG, "FP_BENCH_JSON_END");
    }
}
