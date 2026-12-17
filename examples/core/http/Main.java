import ziran.Http;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var req = Values.record("url", "https://ziran-lang.org/core", "method", "GET",
            "headers", Values.array(), "body", "", "timeout", 10000, "maxBytes",
            524288);
        var started = Http.start(req);
        var response = Http.poll(Values.get(started, "id"));
        while (Values.equal(Values.get(response, "state"), "pending")) {
            Http.sleep(10);
            response = Http.poll(Values.get(started, "id"));
        }
        System.out.println(Values.get(response, "status"));
    }
}
