import ziran.Values;
import ziran.Zip;

public class Main {
    public static void main(String[] args) {
        var bytes = Values.bytes(Values.array(0, 255, 65, 66));
        var packed = Zip.gzipSync(bytes, Values.record("level", 6));
        var original = Zip.gunzipSync(packed, Values.record("maxOutputLength", 4));
        System.out.println(Values.get(original, "length"));
        System.out.println(Values.get(original, 1));
    }
}
