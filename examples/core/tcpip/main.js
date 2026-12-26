import { print } from "ziran";
import {
  start,
  udpBind,
  udpSend,
  poll,
  receive,
  closeEndpoint
} from "ziran/tcpip/tcpip";

export function main() {
  start("10.0.0.1", "fd00::1");
  const sock = udpBind("fd00::1", 9000);
  udpSend(sock, "fd00::1", 9000, "00ff41");
  poll(0);
  print(receive(sock));
  closeEndpoint(sock);
}
