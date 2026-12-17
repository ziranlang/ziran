import ziran.Ocr;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var result = Ocr.recognize(-1);
        System.out.println(Values.get(result, "state"));
        System.out.println(Values.get(result, "reason"));
    }
}
