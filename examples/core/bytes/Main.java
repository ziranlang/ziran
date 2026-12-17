import ziran.Bytes;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var text = Bytes.encodeHex(Values.array(0, 15, 128, 255));
        System.out.println(text);
        var bytes = Bytes.decodeHex(text);
        System.out.println(Values.get(bytes, 2));
        var decoded =
            Bytes.decodeUtf16(Values.array(65, 0, 233, 0, 61, 216, 0, 222), true);
        System.out.println(Values.get(decoded, "text"));
        var invalid = Bytes.decodeUtf16(Values.array(0, 216), true);
        System.out.println(Values.get(invalid, "code"));
    }
}
