import ziran.Assembly;
public class Main {
    public static void main(String[] args) {
        System.out.println(Assembly.preprocess(
            "#define WIDTH 8\n#if WIDTH == 8\n.byte WIDTH\n#endif"));
    }
}
