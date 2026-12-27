import com.google.zxing.BarcodeFormat;
import com.google.zxing.MultiFormatWriter;
import com.google.zxing.common.BitMatrix;

/** Emit one row for linear symbols and every row for QR. */
public final class Frames {
    public static void main(String[] args) throws Exception {
        for (String value : args) {
            String[] fields = value.split(":", 2);
            BarcodeFormat format = BarcodeFormat.valueOf(fields[0]);
            int width = format == BarcodeFormat.QR_CODE ? 96 : 224;
            int height = format == BarcodeFormat.QR_CODE ? 96 : 1;
            BitMatrix image =
                new MultiFormatWriter().encode(fields[1], format, width, height);
            StringBuilder bits = new StringBuilder();
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    bits.append(image.get(x, y) ? '1' : '0');
                }
            }
            System.out.println(bits);
        }
    }
}
