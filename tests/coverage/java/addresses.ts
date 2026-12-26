import type { Case } from "./cases.ts";
export const addresses: Case[] = [];
const ip = "java.net.InetAddress",
  v4 = "java.net.Inet4Address",
  v6 = "java.net.Inet6Address",
  ep = "java.net.InetSocketAddress",
  packet = "java.net.DatagramPacket",
  socket = "java.net.SocketAddress",
  str = "java.lang.String";
function test(owner: string, sig: string, setup: string, expr: string) {
  const api = owner + "." + sig;
  addresses.push({
    api,
    id: "address-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception e){throw new RuntimeException("address failed");}`,
    expression: "out"
  });
}
const bytes = "new byte[]{-64,0,2,17}",
  six = "new byte[]{-2,-128,0,0,0,0,0,0,0,0,0,0,0,0,0,7}",
  addr = `${ip}.getByAddress("sample",${bytes})`,
  endpoint = `new ${ep}(${addr},4040)`,
  scoped = `${v6}.getByAddress("node",${six},3)`;
for (const [sig, expr] of [
  ["getByAddress(byte[])", `getByAddress(${bytes}).getHostAddress()`],
  [`getByAddress(${str},byte[])`, `getByAddress("sample",${bytes}).toString()`],
  [`getByName(${str})`, 'getByName("2001:db8::71").getHostAddress()'],
  [`getAllByName(${str})`, 'getAllByName("192.0.2.19")[0].getHostAddress()'],
  ["getLoopbackAddress()", "getLoopbackAddress().isLoopbackAddress()"]
])
  test(ip, sig, "", ip + "." + expr);
test(ip, "getHostName()", "", addr + ".getHostName()");
test(ip, "toString()", "", addr + ".toString()");
test(v6, `getByAddress(${str},byte[],int)`, "", scoped + ".getHostAddress()");
test(v6, "getScopeId()", "", scoped + ".getScopeId()");
test(v6, "getScopedInterface()", "", scoped + ".getScopedInterface()==null");
const flags = [
  ["AnyLocalAddress", "0.0.0.0", "::"],
  ["LinkLocalAddress", "169.254.4.5", "fe80::5"],
  ["LoopbackAddress", "127.0.0.2", "::1"],
  ["MCGlobal", "226.1.2.3", "ff0e::1"],
  ["MCLinkLocal", "224.0.0.9", "ff02::1"],
  ["MCNodeLocal", "224.0.0.1", "ff01::1"],
  ["MCOrgLocal", "239.193.4.5", "ff08::1"],
  ["MCSiteLocal", "239.255.1.1", "ff05::1"],
  ["MulticastAddress", "239.5.6.7", "ff02::2"],
  ["SiteLocalAddress", "172.17.2.3", "fec0::1"],
  ["IPv4CompatibleAddress", "", "::123"]
];
for (const owner of [ip, v4, v6]) {
  const cast = owner === ip ? "" : `(${owner})`,
    value = owner === v6 ? scoped : cast + addr,
    setup = `${owner} a=${value};`;
  for (const [sig, expr] of [
    ["getAddress()", "a.getAddress()[0]"],
    ["getHostAddress()", "a.getHostAddress()"],
    ["hashCode()", "a.hashCode()"],
    ["equals(java.lang.Object)", `a.equals(${value})`]
  ])
    test(owner, sig, setup, expr);
  for (const [name, four, sixth] of flags) {
    if (!four && owner !== v6) continue;
    const method = `is${name}()`;
    test(
      owner,
      method,
      `${owner} a=${cast}${ip}.getByName("${owner === v6 ? sixth : four}");${owner} b=${cast}${ip}.getByName("${owner === v6 ? "2001:db8::1" : "192.0.2.1"}");`,
      `a.${method}+"/"+b.${method}`
    );
  }
}
const unresolved = `${ep}.createUnresolved("server.invalid",7000)`;
for (const [sig, expr] of [
  ["int", "9000"],
  [`${ip},int`, addr + ",4040"],
  [`${str},int`, '"192.0.2.12",22']
])
  test(ep, `InetSocketAddress(${sig})`, "", `new ${ep}(${expr}).toString()`);
test(ep, `createUnresolved(${str},int)`, "", unresolved + ".getHostString()");
for (const method of [
  "getAddress",
  "getHostName",
  "getHostString",
  "getPort",
  "hashCode",
  "isUnresolved",
  "toString",
  "equals"
])
  test(
    ep,
    method + "(" + (method === "equals" ? "java.lang.Object" : "") + ")",
    `var a=${["getHostString", "isUnresolved", "toString"].includes(method) ? unresolved : endpoint};`,
    method === "equals"
      ? `a.equals(${endpoint})`
      : `a.${method}()` + (method === "getAddress" ? ".getHostAddress()" : "")
  );
for (const off of [false, true])
  for (const [sig, expr] of [
    ["", ""],
    [`,${ip},int`, `,${addr},4040`],
    [`,${socket}`, `,${endpoint}`]
  ])
    test(
      packet,
      `DatagramPacket(byte[],${off ? "int," : ""}int${sig})`,
      `var a=new ${packet}(${bytes},${off ? "1," : ""}3${expr});`,
      'a.getOffset()+"/"+a.getLength()+"/"+a.getPort()'
    );
const pre = `var a=new ${packet}(${bytes},1,2,${endpoint});`;
for (const [name, read] of [
  ["Address", ".getHostAddress()"],
  ["Data", "[3]"],
  ["Length", ""],
  ["Offset", ""],
  ["Port", ""],
  ["SocketAddress", ".toString()"]
])
  test(packet, `get${name}()`, pre, `a.get${name}()${read}`);
for (const [name, sig, arg, read] of [
  ["Address", ip, scoped, "getAddress().getHostAddress()"],
  ["Data", "byte[]", "new byte[]{7,8}", "getLength()"],
  ["Data", "byte[],int,int", bytes + ",2,1", "getOffset()"],
  ["Length", "int", "3", "getLength()"],
  ["Port", "int", "8000", "getPort()"],
  ["SocketAddress", socket, `new ${ep}(${addr},8080)`, "getPort()"]
])
  test(packet, `set${name}(${sig})`, pre + `a.set${name}(${arg});`, "a." + read);
