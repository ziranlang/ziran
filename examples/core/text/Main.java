import ziran.Text;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var doc = Text.parseDocument("# Notes\n\nHello **world**.");
        var first = Values.get(Values.get(doc, "children"), 0);
        System.out.println(Values.get(first, "kind"));
        System.out.println(Text.renderHtml(doc).trim());
    }
}
