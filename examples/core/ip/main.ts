import { print } from "ziran";
import { Ip } from "ziran/ip/ip.c";

export function main() {
  print(Ip.address("2001:0DB8:0:0::1"));
  const net = Ip.network("192.0.2.129/25");
  if (net && Ip.contains(net, "192.0.2.200")) {
    print(net);
  }
}
