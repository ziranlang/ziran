import { print } from "ziran";
import {
  start,
  udpBind,
  udpSend,
  poll,
  tcpAccept,
  tcpConnect,
  tcpListen,
  tcpWrite,
  closeEndpoint,
  outputPacket,
  inputPacket,
  receive
} from "ziran/tcpip/tcpip";

function run(local: string, peer: string) {
  const datagram = udpBind(local, 9030);
  udpSend(datagram, peer, 9030, "00ff410080");
  const packet = outputPacket();
  print(packet);
  print(inputPacket(packet.slice(0, -2)) < 0 ? "reject" : "accept");
  const udp = udpBind(local, 9031);
  udpSend(datagram, local, 9031, "00ff410080");
  poll(0);
  print(receive(udp));
  closeEndpoint(udp);
  closeEndpoint(datagram);
  const listener = tcpListen(local, 9040);
  const client = tcpConnect(local, 9040);
  const pending = tcpAccept(listener);
  poll(10);
  const server = tcpAccept(listener);
  print(pending === 0 && server > 0 ? "connected" : "failed");
  tcpWrite(client, "00ff410080");
  poll(10);
  print(receive(server));
  tcpWrite(server, "800041ff00");
  poll(10);
  print(receive(client));
  closeEndpoint(client);
  poll(10);
  print(receive(server));
  closeEndpoint(server);
  closeEndpoint(listener);
  poll(10);
  const remote = tcpConnect(peer, 9050);
  print(outputPacket());
  poll(4000);
  print(outputPacket());
  closeEndpoint(remote);
  while (outputPacket() !== "") {
    /* drain remaining control packets */
  }
}

export function main() {
  start("10.0.0.1", "fd00::1");
  run("10.0.0.1", "10.0.0.2");
  run("fd00::1", "fd00::2");
}
