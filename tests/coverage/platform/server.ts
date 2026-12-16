// Harness HTTP and WebSocket server for the platform parity programs. The
// routes are deterministic so every backend observes identical responses.
// WebSocket echo frames exercise text and binary paths plus the closing
// handshake from modules/websocket.

import crypto from "node:crypto";
import http from "node:http";
import type { IncomingMessage, ServerResponse } from "node:http";
import type { Duplex } from "node:stream";

const GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

const CORS = {
  "Access-Control-Allow-Origin": "*",
  "Access-Control-Allow-Headers": "X-Probe, If-None-Match, Content-Type",
  "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
  "Access-Control-Expose-Headers": "ETag"
} as const;

export interface HarnessServer {
  port: number;
  close: () => Promise<void>;
}

const sockets = new Set<Duplex>();

function text(response: ServerResponse, status: number, body: string, etag?: string) {
  const headers: Record<string, string> = {
    ...CORS,
    "Content-Type": "text/plain; charset=utf-8"
  };

  if (etag !== undefined) {
    headers.ETag = etag;
  }

  response.writeHead(status, headers);
  response.end(body);
}

function route(request: IncomingMessage, response: ServerResponse): void {
  const path = new URL(request.url ?? "/", "http://127.0.0.1").pathname;

  if (request.method === "OPTIONS") {
    response.writeHead(204, CORS);
    response.end();

    return;
  }

  if (path === "/text") {
    text(response, 200, "probe-body", '"probe-1"');

    return;
  }

  if (path === "/etag") {
    const match = request.headers["if-none-match"];

    if (match !== undefined && match.includes("probe-1")) {
      text(response, 304, "");
    } else {
      text(response, 200, "etag-body", '"probe-1"');
    }

    return;
  }

  if (path === "/echo") {
    const chunks: Buffer[] = [];

    request.on("data", (chunk: Buffer) => chunks.push(chunk));
    request.on("end", () =>
      text(response, 200, Buffer.concat(chunks).toString("utf8"))
    );

    return;
  }

  if (path === "/raw") {
    const chunks: Buffer[] = [];

    request.on("data", (chunk: Buffer) => chunks.push(chunk));
    request.on("end", () => {
      response.writeHead(200, {
        ...CORS,
        "Content-Type": "application/octet-stream"
      });
      response.end(Buffer.concat(chunks));
    });

    return;
  }

  if (path === "/headers") {
    text(response, 200, String(request.headers["x-probe"] ?? ""));

    return;
  }

  if (path === "/binary") {
    const bytes = Buffer.from(
      Array.from({ length: 16 }, (_, index) => (index * 17 + 3) % 256)
    );
    response.writeHead(200, { ...CORS, "Content-Type": "application/octet-stream" });
    response.end(bytes);

    return;
  }

  text(response, 404, "missing");
}

type Frame = { opcode: number; payload: Buffer };

function encodeFrame(opcode: number, payload: Buffer): Buffer {
  const length = payload.length;
  let header: Buffer;

  if (length < 126) {
    header = Buffer.from([0x80 | opcode, length]);
  } else if (length < 65536) {
    header = Buffer.alloc(4);
    header[0] = 0x80 | opcode;
    header[1] = 126;
    header.writeUInt16BE(length, 2);
  } else {
    header = Buffer.alloc(10);
    header[0] = 0x80 | opcode;
    header[1] = 127;
    header.writeBigUInt64BE(BigInt(length), 2);
  }

  return Buffer.concat([header, payload]);
}

function connectSocket(socket: Duplex): void {
  let buffer = Buffer.alloc(0);

  sockets.add(socket);
  socket.on("close", () => {
    sockets.delete(socket);
  });
  socket.on("error", () => socket.destroy());

  socket.on("data", (chunk: Buffer) => {
    buffer = Buffer.concat([buffer, chunk]);

    for (;;) {
      const frame = readFrame(buffer);

      if (frame === undefined) {
        return;
      }

      buffer = buffer.subarray(frame.consumed);
      handleFrame(socket, frame);
    }
  });
}

function readFrame(
  buffer: Buffer
): { opcode: number; payload: Buffer; consumed: number } | undefined {
  if (buffer.length < 2) {
    return undefined;
  }

  const opcode = buffer[0] & 0x0f;
  const masked = (buffer[1] & 0x80) !== 0;
  let length = buffer[1] & 0x7f;
  let offset = 2;

  if (length === 126) {
    if (buffer.length < 4) {
      return undefined;
    }

    length = buffer.readUInt16BE(2);
    offset = 4;
  } else if (length === 127) {
    if (buffer.length < 10) {
      return undefined;
    }

    length = Number(buffer.readBigUInt64BE(2));
    offset = 10;
  }

  const maskLength = masked ? 4 : 0;

  if (buffer.length < offset + maskLength + length) {
    return undefined;
  }

  const mask = masked ? buffer.subarray(offset, offset + 4) : undefined;
  offset += maskLength;
  const payload = Buffer.from(buffer.subarray(offset, offset + length));

  if (mask !== undefined) {
    for (let i = 0; i < payload.length; i += 1) {
      payload[i] ^= mask[i % 4];
    }
  }

  return { opcode, payload, consumed: offset + length };
}

function handleFrame(socket: Duplex, frame: { opcode: number; payload: Buffer }): void {
  if (frame.opcode === 0x8) {
    const reply = frame.payload.length >= 2 ? frame.payload : Buffer.alloc(0);
    socket.end(encodeFrame(0x8, reply.subarray(0, Math.min(reply.length, 126))));

    return;
  }

  if (frame.opcode === 0x9) {
    socket.write(encodeFrame(0xa, frame.payload));

    return;
  }

  if (frame.opcode === 0xa) {
    return;
  }

  if (frame.opcode === 0x1 || frame.opcode === 0x2) {
    socket.write(encodeFrame(frame.opcode, frame.payload));
  }
}

export async function listen(port: number): Promise<HarnessServer> {
  const server = http.createServer(route);

  server.on("upgrade", (request: IncomingMessage, socket: Duplex) => {
    const path = new URL(request.url ?? "/", "http://127.0.0.1").pathname;
    const key = request.headers["sec-websocket-key"];

    if (path !== "/ws" || typeof key !== "string") {
      socket.destroy();

      return;
    }

    const accept = crypto
      .createHash("sha1")
      .update(key + GUID)
      .digest("base64");
    socket.write(
      `HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`
    );
    connectSocket(socket);
  });

  await new Promise<void>((resolve, reject) => {
    server.once("error", reject);
    server.listen(port, "127.0.0.1", resolve);
  });
  const address = server.address();
  const bound = typeof address === "object" && address !== null ? address.port : port;

  return {
    port: bound,
    close: () =>
      new Promise<void>((resolve) => {
        server.close(() => resolve());

        for (const socket of [...sockets]) {
          socket.destroy();
        }

        resolve();
      })
  };
}

if (process.argv[1] !== undefined && import.meta.url.endsWith(process.argv[1])) {
  const port = Number(process.argv[2] ?? 47911);
  const harness = await listen(port);
  console.log(`platform harness server on ${harness.port}`);
}
