import ziran.Ui;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var rows = Ui.gridRows(Values.array(1, 2, 3, 4, 5), 2);
        System.out.println(Values.get(rows, "length"));
        System.out.println(Values.get(Values.get(rows, 2), 0));
        var doc = Ui.MarkdownView(
            Values.record("source", "# café 😀\n\n[Guide](./guide.md)"));
        var children = Values.get(doc, "children");
        System.out.println(Values.get(Values.get(children, 0), "tag"));
        var link = Values.get(Values.get(Values.get(children, 2), "children"), 0);
        System.out.println(Values.get(Values.get(link, "props"), "href"));
    }
}
