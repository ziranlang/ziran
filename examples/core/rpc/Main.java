import ziran.Rpc;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var response =
            Rpc.revisionReply("{\"status\":\"ok\",\"data\":{\"revision\":\"r2\"}}");
        System.out.println(Values.get(response, "revision"));
        System.out.println(Values.get(Rpc.revisionReply("not json"), "status"));
    }
}
