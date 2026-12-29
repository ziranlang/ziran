import ziran.Assembler;
import ziran.Values;
public class Main {
    public static void main(String[] args) {
        var obj = Assembler.assemble(".globl answer\nanswer: mov $42, %eax\nret\n");
        System.out.println(Values.get(obj, 18));
        System.out.println(Values.get(obj, 65));
    }
}
