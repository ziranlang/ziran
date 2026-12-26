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

// Extra assertions gate the existing fixed-size transcript. A diagnostic
// makes the runner reject the transcript without inflating the case count.
function verify(ok: boolean, label: string) {
  if (!ok) {
    print(label);
  }
}

function reverse(packet: string, ipv4: boolean) {
  // Swapping the two addresses preserves both one's-complement sums.
  if (ipv4) {
    return (
      packet.slice(0, 24) +
      packet.slice(32, 40) +
      packet.slice(24, 32) +
      packet.slice(40)
    );
  }
  return (
    packet.slice(0, 16) + packet.slice(48, 80) + packet.slice(16, 48) + packet.slice(80)
  );
}

function echo(ipv4: boolean) {
  // Fixed echo vectors include an odd length, NULs and independent checksums.
  const request = ipv4
    ? "4500002100000000400166da0a0000020a000001080031fa0102030400ff410080"
    : "60000000000d3a40fd000000000000000000000000000002fd0000000000000000000000000000018000bfad0102030400ff410080";
  const response = ipv4
    ? "0a0000010a000002000039fa0102030400ff410080"
    : "fd000000000000000000000000000001fd0000000000000000000000000000028100bead0102030400ff410080";
  verify(
    inputPacket(request.slice(0, -2) + "81") === 0 && outputPacket() === "",
    "corrupt ICMP accepted"
  );
  verify(
    inputPacket(request) === 0 && outputPacket().slice(ipv4 ? 24 : 16) === response,
    "ICMP echo mismatch"
  );
}

function fragments(id: number, peer: string, ipv4: boolean, payload: string) {
  verify(udpSend(id, peer, 9030, payload) === 0, "fragment send failed");
  const head = outputPacket();
  const tail = outputPacket();
  if (ipv4) {
    verify(
      head.slice(12, 16) === "2000" &&
        tail.slice(12, 16) === "00b9" &&
        head.slice(8, 12) === tail.slice(8, 12),
      "IPv4 fragment offset or ID"
    );
  } else {
    verify(
      head.slice(12, 14) === "2c" &&
        head.slice(80, 88) === "11000001" &&
        tail.slice(80, 88) === "110005a8" &&
        head.slice(88, 96) === tail.slice(88, 96),
      "IPv6 fragment offset or ID"
    );
  }
  verify(
    inputPacket(reverse(tail, ipv4)) === 0 && receive(id) === "",
    "premature UDP delivery"
  );
  verify(
    inputPacket(reverse(head, ipv4)) === 0 &&
      receive(id) === payload &&
      receive(id) === "",
    "out-of-order reassembly"
  );
}

function pressure(client: number, server: number, block: string) {
  let sent = "";
  let count = 0;
  while (count < 16 && tcpWrite(client, block) === 0) {
    sent += block;
    count++;
    poll(300);
  }
  verify(count >= 4 && count < 16, "missing TCP backpressure");
  let got = "";
  for (let i = 0; i < 32 && got.length < sent.length; i++) {
    got += receive(server);
    poll(300);
  }
  verify(got === sent && tcpWrite(client, "face") === 0, "TCP window recovery");
  poll(300);
  verify(receive(server) === "face", "TCP resume");
}

function run(local: string, peer: string) {
  const ipv4 = local === "10.0.0.1";
  echo(ipv4);
  let block = "00ff410080";
  for (let i = 0; i < 8; i++) {
    block += block;
  }
  const datagram = udpBind(local, 9030);
  udpSend(datagram, peer, 9030, "00ff410080");
  const packet = outputPacket();
  print(packet);
  print(inputPacket(packet.slice(0, -2)) < 0 ? "reject" : "accept");
  verify(
    udpBind(local, 9030) < 0 && udpSend(datagram, peer, 9030, "zz") < 0,
    "socket validation"
  );
  fragments(datagram, peer, ipv4, block + block.slice(0, 440));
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
  pressure(client, server, block);
  closeEndpoint(client);
  poll(10);
  print(receive(server));
  closeEndpoint(server);
  closeEndpoint(listener);
  poll(10);
  const refused = tcpConnect(local, 9041);
  poll(10);
  verify(
    refused > 0 && receive(refused) === "error" && tcpWrite(refused, "01") < 0,
    "TCP reset"
  );
  closeEndpoint(refused);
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
