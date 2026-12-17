import ziran.Json;
import ziran.Values;

public class Main {
    static void update(String text) {
        var check = Json.read(text);
        if (!Values.equal(Values.get(check, "ok"), true)) {
            System.out.println(
                Values.get(check, "code") + " " + Values.get(check, "offset"));
            return;
        }
        var saved = Values.record("theme", "dark", "size", 12);
        var updated = Json.mergeObject(saved, Values.get(check, "value"));
        System.out.println(
            Values.get(updated, "theme") + " " + Values.get(updated, "size"));
    }

    public static void main(String[] args) {
        update("{\"size\":16,}");
        update("{\"size\":16}");
        var exact = Json.readExactNumbers("{\"id\":123456789012345678901}");
        System.out.println(Values.get(Values.get(exact, "value"), "id"));
    }
}
