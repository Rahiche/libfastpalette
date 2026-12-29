// Auditable OpenJDK 24 Panama FFM vs javax.imageio.ImageIO + AOSP-style 5-bit ColorCutQuantizer
import java.awt.image.BufferedImage;
import java.io.ByteArrayInputStream;
import java.lang.foreign.*;
import java.lang.invoke.MethodHandle;
import java.nio.file.*;
import java.util.*;
import javax.imageio.*;
import javax.imageio.stream.ImageInputStream;

public class BenchJavaRivals {
    static double nowMs() { return System.nanoTime() * 1e-6; }

    static class VBox {
        int r0, r1, g0, g1, b0, b1, count;
        VBox(int r0, int r1, int g0, int g1, int b0, int b1, int count) {
            this.r0=r0; this.r1=r1; this.g0=g0; this.g1=g1; this.b0=b0; this.b1=b1; this.count=count;
        }
    }

    static List<String> colorCutQuantize(BufferedImage img, int maxColors) {
        int w = img.getWidth(), h = img.getHeight();
        int[] px = img.getRGB(0, 0, w, h, null, 0, w);
        int[] hist = new int[32768];
        for (int p : px) {
            int r = (p >> 19) & 31, g = (p >> 11) & 31, b = (p >> 3) & 31;
            hist[(r << 10) | (g << 5) | b]++;
        }
        List<VBox> boxes = new ArrayList<>();
        boxes.add(new VBox(0, 31, 0, 31, 0, 31, px.length));
        while (boxes.size() < maxColors) {
            int best = -1; long bestSc = -1;
            for (int i = 0; i < boxes.size(); i++) {
                VBox b = boxes.get(i);
                int sp = Math.max(b.r1 - b.r0, Math.max(b.g1 - b.g0, b.b1 - b.b0));
                if (sp > 0 && b.count > 1 && (long)b.count * sp > bestSc) {
                    bestSc = (long)b.count * sp; best = i;
                }
            }
            if (best < 0) break;
            VBox b = boxes.remove(best);
            int dr = b.r1 - b.r0, dg = b.g1 - b.g0, db = b.b1 - b.b0;
            int axis = (dg >= dr && dg >= db) ? 1 : ((db >= dr && db >= dg) ? 2 : 0);
            int acc = 0, target = b.count / 2;
            if (axis == 0) {
                int sp = b.r0;
                for (int r = b.r0; r < b.r1; r++) {
                    for (int g = b.g0; g <= b.g1; g++) {
                        int base = (r << 10) | (g << 5);
                        for (int bl = b.b0; bl <= b.b1; bl++) acc += hist[base | bl];
                    }
                    sp = r; if (acc >= target) break;
                }
                if (acc > 0) boxes.add(new VBox(b.r0, sp, b.g0, b.g1, b.b0, b.b1, acc));
                if (b.count - acc > 0) boxes.add(new VBox(sp + 1, b.r1, b.g0, b.g1, b.b0, b.b1, b.count - acc));
            } else if (axis == 1) {
                int sp = b.g0;
                for (int g = b.g0; g < b.g1; g++) {
                    for (int r = b.r0; r <= b.r1; r++) {
                        int base = (r << 10) | (g << 5);
                        for (int bl = b.b0; bl <= b.b1; bl++) acc += hist[base | bl];
                    }
                    sp = g; if (acc >= target) break;
                }
                if (acc > 0) boxes.add(new VBox(b.r0, b.r1, b.g0, sp, b.b0, b.b1, acc));
                if (b.count - acc > 0) boxes.add(new VBox(b.r0, b.r1, sp + 1, b.g1, b.b0, b.b1, b.count - acc));
            } else {
                int sp = b.b0;
                for (int bl = b.b0; bl < b.b1; bl++) {
                    for (int r = b.r0; r <= b.r1; r++) {
                        for (int g = b.g0; g <= b.g1; g++) acc += hist[(r << 10) | (g << 5) | bl];
                    }
                    sp = bl; if (acc >= target) break;
                }
                if (acc > 0) boxes.add(new VBox(b.r0, b.r1, b.g0, b.g1, b.b0, sp, acc));
                if (b.count - acc > 0) boxes.add(new VBox(b.r0, b.r1, b.g0, b.g1, sp + 1, b.b1, b.count - acc));
            }
        }
        List<String> out = new ArrayList<>();
        for (VBox b : boxes) {
            long sr = 0, sg = 0, sb = 0, sw = 0;
            for (int r = b.r0; r <= b.r1; r++)
                for (int g = b.g0; g <= b.g1; g++) {
                    int base = (r << 10) | (g << 5);
                    for (int bl = b.b0; bl <= b.b1; bl++) {
                        int c = hist[base | bl];
                        if (c > 0) { sr += (long)(r*8+4)*c; sg += (long)(g*8+4)*c; sb += (long)(bl*8+4)*c; sw += c; }
                    }
                }
            if (sw > 0) out.add(String.format("#%02x%02x%02x", (int)(sr/sw), (int)(sg/sw), (int)(sb/sw)));
        }
        return out;
    }

    static BufferedImage readSubsampled(byte[] bytes, int maxDim) throws Exception {
        try (ImageInputStream iis = ImageIO.createImageInputStream(new ByteArrayInputStream(bytes))) {
            Iterator<ImageReader> it = ImageIO.getImageReaders(iis);
            ImageReader reader = it.next();
            try {
                reader.setInput(iis);
                int w = reader.getWidth(0), h = reader.getHeight(0);
                int sub = Math.max(1, Math.max(w, h) / maxDim);
                ImageReadParam p = reader.getDefaultReadParam();
                p.setSourceSubsampling(sub, sub, 0, 0);
                return reader.read(0, p);
            } finally {
                reader.dispose();
            }
        }
    }

    static String fmtDbl(double[] a) {
        StringBuilder sb = new StringBuilder("[");
        for (int i = 0; i < a.length; i++) {
            if (i > 0) sb.append(", ");
            sb.append(String.format(Locale.US, "%.4f", a[i]));
        }
        return sb.append("]").toString();
    }
    static String fmtHex(List<String> l) {
        StringBuilder sb = new StringBuilder("[");
        for (int i = 0; i < l.size(); i++) {
            if (i > 0) sb.append(", ");
            sb.append('"').append(l.get(i)).append('"');
        }
        return sb.append("]").toString();
    }

    public static void main(String[] args) throws Throwable {
        if (args.length < 2) {
            System.err.println("Usage: BenchJavaRivals <libfastpalette.dylib> <bench_sizes_dir>");
            System.exit(2);
        }
        Path libPath = Path.of(args[0]).toAbsolutePath();
        String benchDir = args[1];
        Linker linker = Linker.nativeLinker();
        int[] sizes = {256, 512, 1024, 1920, 3840};
        String[] fmts = {"base", "prog", "png"};
        int WARMUP = 3, RUNS = 15, SLOW_RUNS = 9;

        try (Arena arena = Arena.ofConfined()) {
            SymbolLookup lib = SymbolLookup.libraryLookup(libPath, arena);
            MethodHandle fpQuant = linker.downcallHandle(
                lib.find("fp_quantize_encoded").orElseThrow(),
                FunctionDescriptor.of(ValueLayout.JAVA_INT,
                    ValueLayout.ADDRESS, ValueLayout.JAVA_LONG,
                    ValueLayout.JAVA_INT, ValueLayout.JAVA_INT,
                    ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
            MethodHandle fpShut = linker.downcallHandle(
                lib.find("fp_jpeg_pool_shutdown").orElseThrow(),
                FunctionDescriptor.ofVoid());

            MemorySegment outColors = arena.allocate(16 * 24);
            MemorySegment outCount = arena.allocate(ValueLayout.JAVA_INT);
            MemorySegment outInfo = arena.allocate(24);

            System.out.println("{");
            System.out.println("  \"java_version\": \"" + System.getProperty("java.version") + "\",");
            System.out.println("  \"cases\": [");
            int ci = 0;
            for (int sz : sizes) {
                for (String fmt : fmts) {
                    String path = fmt.equals("base") ? benchDir + "/s01_tokyo_" + sz + "_base_q75.jpg"
                                : fmt.equals("prog") ? benchDir + "/s01_tokyo_" + sz + "_prog_q85.jpg"
                                : benchDir + "/s01_tokyo_" + sz + ".png";
                    byte[] bytes = Files.readAllBytes(Path.of(path));
                    MemorySegment seg = arena.allocate(bytes.length);
                    seg.copyFrom(MemorySegment.ofArray(bytes));

                    double[] sFp1 = new double[RUNS], sFp4 = new double[RUNS];
                    List<String> pFp1 = new ArrayList<>(), pFp4 = new ArrayList<>();
                    for (int r = -WARMUP; r < RUNS; r++) {
                        double t0 = nowMs();
                        int st = (int) fpQuant.invokeExact(seg, (long) bytes.length, 16, 48, outColors, outCount, outInfo);
                        double dt = nowMs() - t0;
                        if (st != 0) throw new RuntimeException("fp err " + st);
                        if (r >= 0) sFp1[r] = dt;
                        if (r == RUNS - 1) {
                            int n = outCount.get(ValueLayout.JAVA_INT, 0);
                            for (int k = 0; k < n; k++) pFp1.add(String.format("#%06x", outColors.get(ValueLayout.JAVA_INT, (long)k * 24) & 0xFFFFFF));
                        }
                    }
                    for (int r = -WARMUP; r < RUNS; r++) {
                        double t0 = nowMs();
                        int st = (int) fpQuant.invokeExact(seg, (long) bytes.length, 16, 48 | 64, outColors, outCount, outInfo);
                        double dt = nowMs() - t0;
                        if (st != 0) throw new RuntimeException("fp err " + st);
                        if (r >= 0) sFp4[r] = dt;
                        if (r == RUNS - 1) {
                            int n = outCount.get(ValueLayout.JAVA_INT, 0);
                            for (int k = 0; k < n; k++) pFp4.add(String.format("#%06x", outColors.get(ValueLayout.JAVA_INT, (long)k * 24) & 0xFFFFFF));
                        }
                    }

                    int nr = (sz >= 1920) ? SLOW_RUNS : RUNS;
                    double[] sSub = new double[nr], sFull = new double[nr];
                    List<String> pSub = new ArrayList<>(), pFull = new ArrayList<>();
                    for (int r = -2; r < nr; r++) {
                        double t0 = nowMs();
                        BufferedImage bi = readSubsampled(bytes, 112);
                        List<String> pal = colorCutQuantize(bi, 16);
                        double dt = nowMs() - t0;
                        if (r >= 0) sSub[r] = dt;
                        if (r == nr - 1) pSub = pal;
                    }
                    for (int r = -2; r < nr; r++) {
                        double t0 = nowMs();
                        BufferedImage bi = ImageIO.read(new ByteArrayInputStream(bytes));
                        List<String> pal = colorCutQuantize(bi, 16);
                        double dt = nowMs() - t0;
                        if (r >= 0) sFull[r] = dt;
                        if (r == nr - 1) pFull = pal;
                    }

                    ci++;
                    String comma = (ci < 15) ? "," : "";
                    System.out.println("    {");
                    System.out.printf(Locale.US, "      \"size\": %d, \"fmt\": \"%s\", \"bytes\": %d,%n", sz, fmt, bytes.length);
                    System.out.println("      \"methods\": {");
                    System.out.println("        \"fp_t1\": {\"samples_ms\": " + fmtDbl(sFp1) + ", \"palette_hex\": " + fmtHex(pFp1) + "},");
                    System.out.println("        \"fp_t4\": {\"samples_ms\": " + fmtDbl(sFp4) + ", \"palette_hex\": " + fmtHex(pFp4) + "},");
                    System.out.println("        \"imageio_subsampled_aosp\": {\"samples_ms\": " + fmtDbl(sSub) + ", \"palette_hex\": " + fmtHex(pSub) + "},");
                    System.out.println("        \"imageio_full_aosp\": {\"samples_ms\": " + fmtDbl(sFull) + ", \"palette_hex\": " + fmtHex(pFull) + "}");
                    System.out.println("      }");
                    System.out.println("    }" + comma);
                }
            }
            System.out.println("  ]");
            System.out.println("}");
            fpShut.invokeExact();
        }
    }
}
