// HTTP module coverage against the harness server: text transfers with an
// entity tag, header and POST round trips, conditional revalidation with a
// 304 answer, a 404 status, binary chunk reads and validation errors.

import {
  executeBinary,
  poll,
  pollBytes,
  readBytes,
  start,
  startBytes
} from "../../../../modules/http/text";
import type { Result } from "../../../../modules/http/text";
import { httpBase } from "../config.ts";
import { setTimeout as delay } from "../../../../modules/process/timers-promises.c";
import { check } from "./harness.ts";

// A host timer lets fetch callbacks run between polls; awaiting a resolved
// value alone can starve network callbacks in the browser.
const TRANSFERS = 400000;

async function drive(id: number): Promise<Result> {
  let result = poll(id);
  let turns = 0;

  while (
    (result.state === "pending" || result.state === "started") &&
    turns < TRANSFERS
  ) {
    await delay(1);
    turns += 1;
    result = poll(id);
  }

  return result;
}

export async function run(): Promise<void> {
  const opened = start({
    url: `${httpBase}/text`,
    method: "GET",
    headers: [],
    body: "",
    timeout: 30000,
    maxBytes: 65536
  });
  check("http-start-accepted", opened.state === "started", "GET request started");

  const text = opened.state === "started" ? await drive(opened.id) : opened;
  check(
    "http-get-text",
    text.state === "done" &&
      text.status === 200 &&
      text.body === "probe-body" &&
      text.etag === '"probe-1"',
    "GET returns the body, 200 status and entity tag"
  );

  const echo = start({
    url: `${httpBase}/echo`,
    method: "POST",
    headers: [],
    body: "hello-parity",
    timeout: 30000,
    maxBytes: 65536
  });
  const echoed = echo.state === "started" ? await drive(echo.id) : echo;
  check(
    "http-post-echo",
    echoed.state === "done" && echoed.status === 200 && echoed.body === "hello-parity",
    "POST body reaches the server and comes back unchanged"
  );

  const headered = start({
    url: `${httpBase}/headers`,
    method: "GET",
    headers: [{ name: "X-Probe", value: "platform-parity" }],
    body: "",
    timeout: 30000,
    maxBytes: 65536
  });
  const headeredResult =
    headered.state === "started" ? await drive(headered.id) : headered;
  check(
    "http-custom-header",
    headeredResult.state === "done" && headeredResult.body === "platform-parity",
    "custom request header arrives at the server"
  );

  const missing = start({
    url: `${httpBase}/missing`,
    method: "GET",
    headers: [],
    body: "",
    timeout: 30000,
    maxBytes: 65536
  });
  const missingResult = missing.state === "started" ? await drive(missing.id) : missing;
  check(
    "http-status-404",
    missingResult.state === "done" && missingResult.status === 404,
    "404 status is an ordinary done result"
  );

  const conditional = start({
    url: `${httpBase}/etag`,
    method: "GET",
    headers: [],
    body: "",
    timeout: 30000,
    maxBytes: 65536
  });
  const firstTag =
    conditional.state === "started" ? await drive(conditional.id) : conditional;

  const revalidate =
    firstTag.state === "done"
      ? start({
          url: `${httpBase}/etag`,
          method: "GET",
          headers: [{ name: "If-None-Match", value: firstTag.etag }],
          body: "",
          timeout: 30000,
          maxBytes: 65536
        })
      : firstTag;
  const revalidated =
    revalidate.state === "started" ? await drive(revalidate.id) : revalidate;
  check(
    "http-conditional-304",
    revalidated.state === "done" &&
      revalidated.status === 304 &&
      revalidated.body === "",
    "If-None-Match revalidation answers 304 with an empty body"
  );

  const binary = startBytes({
    url: `${httpBase}/binary`,
    headers: [],
    timeout: 30000,
    maxBytes: 65536
  });
  let earlyRead = "";

  if (binary.state === "started") {
    const premature = readBytes(binary.id);

    if (premature.state === "error") {
      earlyRead = premature.error;
    }
  }

  check(
    "http-binary-not-ready",
    earlyRead === "not_ready",
    "reading bytes before the transfer completes reports not_ready"
  );

  let bytesResult = binary.state === "started" ? pollBytes(binary.id) : binary;

  let turns = 0;

  while (
    binary.state === "started" &&
    (bytesResult.state === "pending" || bytesResult.state === "started") &&
    turns < TRANSFERS
  ) {
    await delay(1);
    turns += 1;
    bytesResult = pollBytes(binary.id);
  }

  if (binary.state === "started" && bytesResult.state === "bytes") {
    const chunk = readBytes(binary.id);
    const expected = [];

    for (let i = 0; i < 16; i += 1) {
      expected.push((i * 17 + 3) % 256);
    }

    const matched =
      chunk.state === "chunk" &&
      chunk.last &&
      chunk.bytes.length === 16 &&
      expected.every((byte, index) => chunk.bytes[index] === byte);
    check(
      "http-binary-chunk",
      matched,
      "binary transfer returns one final chunk with the expected bytes"
    );
  } else {
    check("http-binary-chunk", false, "binary transfer did not reach the bytes state");
  }

  const rejected = start({
    url: "not-a-url",
    method: "GET",
    headers: [],
    body: "",
    timeout: 30000,
    maxBytes: 65536
  });
  check(
    "http-invalid-url-error",
    rejected.state === "error" && rejected.error === "request",
    "invalid URL is rejected before dispatch with the request error"
  );

  // Binary execute must round trip exact raw bytes and response headers.
  const payload = [0, 255, 254, 128, 104, 105];
  const executed = executeBinary({
    url: `${httpBase}/raw`,
    method: "POST",
    headers: [{ name: "Content-Type", value: "application/octet-stream" }],
    body: payload,
    timeout: 30000,
    maxBytes: 65536
  });
  check(
    "http-execute-binary-echo",
    executed.state === "done" &&
      executed.status === 200 &&
      executed.bytes.length === payload.length &&
      payload.every((byte, index) => executed.bytes[index] === byte) &&
      executed.headers.length > 0,
    "binary execute echoes the exact raw bytes and headers"
  );

  const bodyOnGet = executeBinary({
    url: `${httpBase}/raw`,
    method: "GET",
    headers: [],
    body: [1],
    timeout: 30000,
    maxBytes: 65536
  });
  check(
    "http-execute-binary-method",
    bodyOnGet.state === "error" && bodyOnGet.error === "request",
    "GET with a byte body is rejected before dispatch"
  );

  const invalidByte = executeBinary({
    url: `${httpBase}/raw`,
    method: "POST",
    headers: [],
    body: [300],
    timeout: 30000,
    maxBytes: 65536
  });
  check(
    "http-execute-binary-bytes",
    invalidByte.state === "error" && invalidByte.error === "request",
    "byte values outside 0-255 are rejected before dispatch"
  );
}
