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
        if (par.format() != 7 && par.format() != 1) {
            throw new AssertionError("Expected SyncDC or sequential DC, got " + par.format());
        }
        FastPalette.Result refined = fp.extractEncoded(Files.readAllBytes(root.resolve("tests/fixtures/sample_prog_al1.jpg")),
            16, FastPalette.FP_FLAG_DEFAULT_FAST | FastPalette.FP_FLAG_REFINE_PROGRESSIVE_DC);
        FastPalette.Result grid = fp.extractEncoded(Files.readAllBytes(root.resolve("tests/fixtures/sample_prog_al2.jpg")),
            16, FastPalette.FP_FLAG_DEFAULT_FAST);
        if (!refined.colors().equals(grid.colors())) {
            throw new AssertionError("Progressive refinement mismatch");
        }
        byte[] png = Files.readAllBytes(root.resolve("tests/fixtures/grid_rgba.png"));
        int flags = FastPalette.FP_FLAG_DEFAULT_FAST;
        if (fp.extractEncoded(png, 16, flags).sampledPixels() != 1024 * 512 / 4 ||
            fp.extractEncoded(png, 16, flags | FastPalette.FP_FLAG_DENSE_PNG).sampledPixels() != 1024 * 512) {
            throw new AssertionError("PNG sampling mismatch");
        }
        fp.shutdownPool();
        System.out.println("  [PASS] Java 24 Panama FFM binding (cnt=" + par.colors().size()
            + ", top=" + par.colors().get(0).hex() + ", format=" + par.format() + ")");
    }
}
