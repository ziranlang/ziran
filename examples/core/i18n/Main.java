import ziran.I18n;

public class Main {
    public static void main(String[] args) {
        String[] catalogs = {"hello|Hello\n", "hello|Hola\n"};
        System.out.println(I18n.translate(catalogs, 0, "hello"));
        System.out.println(I18n.translate(catalogs, 1, "hello"));
    }
}
