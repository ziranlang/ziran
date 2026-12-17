import ziran.Records;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var names = Values.array("beta", "alpha", "alpha");
        var order = Records.orderedIndices(names);
        System.out.println(Values.get(order, 0));
        System.out.println(Values.get(order, 1));
        System.out.println(Values.get(names, 0));
    }
}
