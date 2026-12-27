import com.google.zxing.BarcodeFormat;
import com.google.zxing.MultiFormatWriter;
import com.google.zxing.common.BitMatrix;
import com.ziran.app.ZxBarcode;
import java.util.Arrays;

public final class ZxBarcodeTest {
    private static final String[] FORMATS = {
        "EAN_13", "EAN_8", "UPC_A", "UPC_E", "CODE_128", "CODE_39"};

    private static byte[] encode(String format, String text, int width, int height)
        throws Exception {
        BitMatrix matrix = new MultiFormatWriter().encode(
            text, BarcodeFormat.valueOf(format), width, height);
        byte[] frame = new byte[width * height];
        for (int i = 0; i < frame.length; i++) {
            frame[i] = matrix.get(i % width, i / width) ? 0 : (byte) 255;
        }
        return frame;
    }

    private static void expect(String[] actual, String... expected) {
        if (expected.length == 0 ? actual != null : !Arrays.equals(actual, expected)) {
            throw new AssertionError("Expected " + Arrays.toString(expected) + ", got "
                + Arrays.toString(actual));
        }
    }

    private static void barcode(String format, String text) throws Exception {
        byte[] frame = encode(format, text, 640, 160);
        expect(ZxBarcode.decodeQr(frame, 640, 160));
        expect(ZxBarcode.decodeOneD(frame, 640, 160, FORMATS), text, format);
        // Sleep's camera rotation followed by the caller's column scan.
        byte[] rotated = new byte[frame.length];
        byte[] columns = new byte[frame.length];
        for (int i = 0; i < frame.length; i++) {
            rotated[i] = frame[(159 - i % 160) * 640 + i / 160];
        }
        for (int i = 0; i < frame.length; i++) {
            columns[i] = rotated[(i % 640) * 160 + i / 640];
        }
        expect(ZxBarcode.decodeOneD(columns, 640, 160, FORMATS), text, format);
    }

    private static void invalid(byte[] frame, int width, int height) {
        expect(ZxBarcode.decodeQr(frame, width, height));
        expect(ZxBarcode.decodeOneD(frame, width, height, FORMATS));
    }

    public static void main(String[] args) throws Exception {
        byte[] qr = encode("QR_CODE", "bathroom mirror", 320, 320);
        expect(ZxBarcode.decodeQr(qr, 320, 320), "bathroom mirror", "QR_CODE");
        expect(ZxBarcode.decodeOneD(qr, 320, 320, FORMATS));
        barcode("EAN_13", "4006381333931");
        barcode("EAN_8", "96385074");
        barcode("UPC_A", "036000291452");
        barcode("UPC_E", "04252614");
        barcode("CODE_128", "Wake-42");
        barcode("CODE_39", "WAKE42");
        barcode("CODE_128", "WAKE42");
        byte[] itf = encode("ITF", "12345678", 640, 160);
        expect(ZxBarcode.decodeOneD(itf, 640, 160, new String[] {"ITF"}), "12345678",
            "ITF");
        expect(ZxBarcode.decodeOneD(itf, 640, 160, FORMATS));
        expect(ZxBarcode.decodeOneD(itf, 640, 160, new String[] {"QR_CODE"}));
        expect(ZxBarcode.decodeOneD(itf, 640, 160, new String[] {"UNKNOWN"}));
        expect(ZxBarcode.decodeOneD(itf, 640, 160, new String[0]));
        expect(ZxBarcode.decodeOneD(itf, 640, 160, null));
        invalid(null, 1, 1);
        invalid(new byte[0], 0, 0);
        invalid(new byte[1], -1, -1);
        invalid(new byte[1], 65536, 65536);
        invalid(new byte[1], 1, 1);
        invalid(qr, 320, 319);
        invalid(qr, 320, 321);
        invalid(new byte[320 * 320], 320, 320);
        invalid(new byte[640 * 160], 640, 160);
        System.out.println("ZXing QR and 1D checks passed");
    }
}
