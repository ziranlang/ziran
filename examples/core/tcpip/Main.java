import ziran.Tcpip;
public class Main {
    public static void main(String[] args) {
        Tcpip.start("10.0.0.1", "fd00::1");
        var sock = Tcpip.udpBind("fd00::1", 9000);
        Tcpip.udpSend(sock, "fd00::1", 9000, "00ff41");
        Tcpip.poll(0);
        System.out.println(Tcpip.receive(sock));
        Tcpip.closeEndpoint(sock);
    }
}
