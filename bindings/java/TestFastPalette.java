import java.nio.file.Files;
import java.nio.file.Path;

public final class TestFastPalette {
    public static void main(String[] args) throws Exception {
        String os = System.getProperty("os.name").toLowerCase();
        String libName = os.contains("mac") ? "libfastpalette.dylib" : "libfastpalette.so";
        Path root = Path.of("").toAbsolutePath();
        FastPalette fp = new FastPalette(root.resolve("build").resolve(libName));
        byte[] jpg = Files.readAllBytes(root.resolve("tests/fixtures/sample_nonrst.jpg"));

        FastPalette.Result seq = fp.extractEncoded(jpg, 16, FastPalette.FP_FLAG_DEFAULT_FAST);
        FastPalette.Result par = fp.extractEncoded(jpg, 16, FastPalette.FP_FLAG_DEFAULT_FAST | FastPalette.FP_FLAG_PARALLEL_JPEG);

        if (!seq.colors().equals(par.colors())) {
            throw new AssertionError("SyncDC-JPEG mismatch vs sequential!");
        }
        if (par.format() != 7) {
            throw new AssertionError("Expected FP_FMT_JPEG_SYNCDC (7), got " + par.format());
        }
        fp.shutdownPool();
        System.out.println("  [PASS] Java 24 Panama FFM binding (cnt=" + par.colors().size()
            + ", top=" + par.colors().get(0).hex() + ", format=SyncDC)");
    }
}
