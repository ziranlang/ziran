// Check wire bytes separately from lwIP, including the pseudo-header sum.
function validSum(bytes: Buffer) {
  let sum = 0;
  for (let i = 0; i < bytes.length; i += 2) {
    sum += (bytes[i] << 8) + (bytes[i + 1] ?? 0);
    sum = (sum & 65535) + (sum >>> 16);
  }
  return sum === 65535;
}

export function transport(output: string) {
  const lines = output.trimEnd().split("\n");
  if (lines.length !== 18) {
    throw Error(`Expected 18 transport observations, got ${lines.length}`);
  }
  const results = [];
  for (const version of [4, 6]) {
    const [packet, truncated, loop, connected, forward, reverse, eof, syn, retry] =
      lines.splice(0, 9);
    const header = version === 4 ? 20 : 40;
    const addresses =
      version === 4
        ? "0a0000010a000002"
        : "fd000000000000000000000000000001fd000000000000000000000000000002";
    const data = Buffer.from(packet, "hex");
    const udp = data.subarray(header);
    const checksum = (bytes: Buffer, protocol: number) =>
      validSum(
        Buffer.concat([
          Buffer.from(addresses, "hex"),
          Buffer.from([0, protocol, bytes.length >>> 8, bytes.length & 255]),
          bytes
        ])
      );
    function check(feature: string, pass: boolean, actual: string) {
      const status = pass ? ("pass" as const) : ("fail" as const);
      return {
        id: `ipv${version}-${feature}`,
        feature,
        status,
        backends: { "typescript/zx": status },
        ...(!pass ? { detail: `Observed ${actual}` } : {})
      };
    }
    const first = Buffer.from(syn, "hex").subarray(header),
      second = Buffer.from(retry, "hex").subarray(header);
    const isSyn = (tcp: Buffer) =>
      tcp.length >= 20 &&
      tcp.readUInt16BE(2) === 9050 &&
      (tcp[13] & 18) === 2 &&
      checksum(tcp, 6);
    results.push(
      check(
        `ipv${version}-header`,
        data.length === header + 13 &&
          data[0] >>> 4 === version &&
          data.subarray(version === 4 ? 12 : 8, header).toString("hex") === addresses &&
          (version === 4
            ? data[0] === 69 &&
              data[9] === 17 &&
              data.readUInt16BE(2) === data.length &&
              validSum(data.subarray(0, 20))
            : data[6] === 17 && data.readUInt16BE(4) === 13),
        packet
      ),
      check(`ipv${version}-length`, truncated === "reject", truncated),
      check(
        "udp-header",
        udp.length === 13 &&
          udp.readUInt16BE(0) === 9030 &&
          udp.readUInt16BE(2) === 9030 &&
          udp.readUInt16BE(4) === 13 &&
          udp.subarray(8).toString("hex") === "00ff410080",
        packet
      ),
      check(
        "udp-checksum",
        udp.length >= 8 && udp.readUInt16BE(6) !== 0 && checksum(udp, 17),
        packet
      ),
      check("udp-delivery", loop === "00ff410080", loop),
      check("tcp-open", connected === "connected" && isSyn(first), connected + syn),
      check(
        "tcp-stream",
        forward === "00ff410080" && reverse === "800041ff00",
        forward + reverse
      ),
      check("tcp-close", eof === "error", eof),
      check(
        "tcp-retransmit",
        isSyn(first) &&
          isSyn(second) &&
          first.subarray(0, 8).equals(second.subarray(0, 8)),
        syn + retry
      )
    );
  }
  return results;
}
