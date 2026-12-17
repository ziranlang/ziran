import ziran.Namespace;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var result = Namespace.namespaceRequest(Values.record("op", "pwd"));
        System.out.println(Values.get(result, "cwd"));
    }
}
