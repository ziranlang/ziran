import ziran.Ip;
public class Main {
    public static void main(String[] args) {
        System.out.println(Ip.address("2001:0DB8:0:0::1"));
        var net = Ip.network("192.0.2.129/25");
        if (Ip.contains(net, "192.0.2.200")) {
            System.out.println(net);
        }
    }
}
