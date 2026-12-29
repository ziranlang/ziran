import ziran.Elf;
import ziran.Values;
public class Main {
    public static void main(String[] args) {
        var obj = Elf.writeFunction("answer", Values.array(184, 42, 0, 0, 0, 195));
        System.out.println(Values.get(obj, 18));
        System.out.println(Values.get(obj, 65));
    }
}
