import ziran.Formula;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var copy = Formula.relocate("=A1*$B$2", 2, 1);
        var edit = Values.record("local", true, "rows", true, "start", 0, "count", 1);
        System.out.println(Formula.shiftReferences(copy, "Sales", edit));
    }
}
