import ziran.Qr;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var code = Qr.encode("Ziran core", "M");
        System.out.println(Values.get(code, "size"));
        System.out.println(Values.get(Values.get(code, "modules"), "length"));
    }
}
