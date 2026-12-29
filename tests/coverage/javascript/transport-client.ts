import type { secureBrowser } from "./secure-browser.ts";
// Close during connection setup. The isolated loopback origin has no HTTP/3 server.
const url = `const url=new window.URL(window.origin);url.protocol='https:';`;
const connect = `const client=new window.WebTransport(url.href);`;
const observe = `const ready=client.ready.catch(e=>e.name);const closed=client.closed.catch(e=>e.name);try{`;
const start = url + connect + observe;
const end = `}finally{client.close();await Promise.all([ready,closed]);}`;

export function transportClient({ group, run }: ReturnType<typeof secureBrowser>) {
  group(
    "WebTransport",
    start,
    {
      "": `print(client instanceof window.WebTransport,client.ready instanceof window.Promise);`,
      prototype: `print(Object.getPrototypeOf(client)===window.WebTransport.prototype,client.constructor===window.WebTransport);`,
      close: `client.close();client.close();print(await ready,await closed);`,
      closed: `const p=client.closed;client.close();print(p===client.closed,await closed);`,
      ready: `const p=client.ready;client.close();print(p===client.ready,await ready);`,
      incomingBidirectionalStreams: `const streams=client.incomingBidirectionalStreams;const reader=streams.getReader();print(streams.locked);reader.releaseLock();print(streams.locked);`,
      incomingUnidirectionalStreams: `const streams=client.incomingUnidirectionalStreams;const reader=streams.getReader();print(streams.locked);reader.releaseLock();print(streams.locked);`,
      datagrams: `print(client.datagrams===client.datagrams,client.datagrams.maxDatagramSize>0);`,
      createBidirectionalStream: `const result=client.createBidirectionalStream();client.close();try{await result;}catch(e){print((e as Error).name);}`,
      createUnidirectionalStream: `const result=client.createUnidirectionalStream();client.close();try{await result;}catch(e){print((e as Error).name);}`
    },
    end
  );
  group(
    "WebTransportDatagramDuplexStream",
    start + `const data=client.datagrams;`,
    {
      "": `print(data instanceof window.WebTransportDatagramDuplexStream,data===client.datagrams);`,
      prototype: `print(Object.getPrototypeOf(data)===window.WebTransportDatagramDuplexStream.prototype,data.constructor===window.WebTransportDatagramDuplexStream);`,
      maxDatagramSize: `print(data.maxDatagramSize,Number.isInteger(data.maxDatagramSize));`,
      readable: `const reader=data.readable.getReader();print(data.readable.locked);reader.releaseLock();print(data.readable.locked);`,
      writable: `const writer=data.writable.getWriter();print(data.writable.locked);writer.releaseLock();print(data.writable.locked);`,
      incomingHighWaterMark: `print(data.incomingHighWaterMark);data.incomingHighWaterMark=3;print(data.incomingHighWaterMark);`,
      outgoingHighWaterMark: `print(data.outgoingHighWaterMark);data.outgoingHighWaterMark=4;print(data.outgoingHighWaterMark);`,
      incomingMaxAge: `print(data.incomingMaxAge);data.incomingMaxAge=125;print(data.incomingMaxAge);`,
      outgoingMaxAge: `print(data.outgoingMaxAge);data.outgoingMaxAge=250;print(data.outgoingMaxAge);`
    },
    end
  );
  for (const [field, value] of Object.entries({
    closeCode: "42",
    reason: "'finished'"
  })) {
    run(
      "WebTransportCloseInfo." + field,
      start +
        `let reads=0;client.close({get ${field}(){reads++;return ${value};}});print(reads,await closed);` +
        end
    );
  }
  for (const [field, value] of Object.entries({
    protocols: "['local']",
    serverCertificateHashes: `[{algorithm:'sha-256',value:new Uint8Array(32)}]`
  })) {
    run(
      "WebTransportOptions." + field,
      url +
        `let reads=0;const client=new window.WebTransport(url.href,{get ${field}(){reads++;return ${value};}});` +
        observe +
        `client.close();print(reads,await ready);` +
        end
    );
  }
  for (const field of ["algorithm", "value"]) {
    run(
      "WebTransportHash." + field,
      url +
        `let reads=0;const hash={algorithm:'sha-256',value:new Uint8Array(32)};const entry={...hash,get ${field}(){reads++;return hash.${field};}};const client=new window.WebTransport(url.href,{serverCertificateHashes:[entry]});` +
        observe +
        `client.close();print(reads,await ready);` +
        end
    );
  }
}
