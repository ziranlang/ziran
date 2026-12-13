// WebSocket module coverage against the harness server: handshake, text and
// binary echo frames, the closing handshake and a refused connection.

import { close, connect, poll, send } from "../../../../modules/websocket/websocket";
import type { Message, Result } from "../../../../modules/websocket/websocket";
import { refusedUrl, websocketUrl } from "../config.ts";
import { check, settle } from "./harness.ts";

const TRANSFERS = 200000;

// The message union carries either text or bytes; these views keep the
// accesses explicit for every backend type checker.
function textOf(message: Message): string | undefined {
  return (message as { text?: string }).text;
}

function bytesOf(message: Message): number[] | undefined {
  return (message as { bytes?: number[] }).bytes;
}

/** Drains events until at least one new message arrives, the connection
 * closes or the turn budget runs out. */
async function drain(id: number): Promise<Result> {
  let turns = 0;

  for (;;) {
    const result = poll(id);

    if (result.state === "events") {
      if (result.messages.length > 0 || result.closed > 0) {
        return result;
      }
    } else if (result.state !== "pending") {
      return result;
    }

    turns += 1;

    if (turns >= TRANSFERS) {
      return { state: "error", error: "budget" };
    }

    await settle(1);
  }
}

/** Waits for the nonzero close code that every backend reports once the
 * closing handshake finished. */
async function waitClosed(id: number): Promise<number> {
  let turns = 0;

  for (;;) {
    const result = poll(id);

    if (result.state === "events" && result.closed > 0) {
      return result.closed;
    }

    if (result.state !== "pending" && result.state !== "events") {
      return 0;
    }

    turns += 1;

    if (turns >= TRANSFERS) {
      return 0;
    }

    await settle(1);
  }
}

export async function run(): Promise<void> {
  const opened = connect({ url: websocketUrl });

  if (opened.state !== "started") {
    check("ws-connect-open", false, `connect returned ${opened.state}`);

    return;
  }

  let state = poll(opened.id);
  let turns = 0;

  if (state.state === "error") {
    // The provider rejected the connection outright, for example a host
    // libcurl built without WebSocket support; the remaining cases cannot
    // run on this backend.
    check(
      "ws-provider-available",
      false,
      `websocket provider could not connect (${state.error})`
    );

    return;
  }

  check("ws-provider-available", true, "websocket provider accepts connections");

  while (state.state === "pending" && turns < TRANSFERS) {
    await settle(1);
    turns += 1;
    state = poll(opened.id);
  }

  check(
    "ws-connect-open",
    state.state === "open",
    "handshake completes with an open state"
  );

  const text = send(opened.id, "parity-ping");
  const echoed = await drain(opened.id);
  const textEchoed =
    echoed.state === "events" &&
    echoed.messages.some(
      (message) => message.id === opened.id && textOf(message) === "parity-ping"
    );
  check(
    "ws-text-echo",
    text.state === "sent" && textEchoed,
    "text frame comes back as a text message with the connection id"
  );

  const binary = send(opened.id, [1, 2, 3]);
  const drained = await drain(opened.id);
  const bytesEchoed =
    drained.state === "events" &&
    drained.messages.some((message) => {
      const payload = bytesOf(message);

      return (
        message.id === opened.id &&
        payload !== undefined &&
        payload.length === 3 &&
        payload[0] === 1 &&
        payload[2] === 3
      );
    });
  check(
    "ws-binary-echo",
    binary.state === "sent" && bytesEchoed,
    "binary frame comes back as a byte message with the same bytes"
  );

  const closed = close(opened.id, 1000);
  const closeCode = await waitClosed(opened.id);
  check(
    "ws-close-handshake",
    closed.state === "sent" || closed.state === "closed",
    "close performs the closing handshake"
  );
  check(
    "ws-closed-event",
    closeCode > 0,
    "the closing handshake surfaces a nonzero close code"
  );

  const refused = connect({ url: refusedUrl });

  if (refused.state === "started") {
    let outcome: Result = { state: "error", error: "budget" };
    turns = 0;

    while (turns < TRANSFERS) {
      outcome = poll(refused.id);

      if (outcome.state === "error") {
        break;
      }

      if (outcome.state === "events" && outcome.closed > 0) {
        break;
      }

      await settle(1);
      turns += 1;
    }

    const refusedObservation =
      outcome.state === "error" || (outcome.state === "events" && outcome.closed > 0);
    check(
      "ws-refused-connection",
      refusedObservation,
      "a closed port surfaces as an error or closed connection"
    );
  } else {
    check(
      "ws-refused-connection",
      refused.state === "error",
      "a closed port surfaces as an error"
    );
  }
}
