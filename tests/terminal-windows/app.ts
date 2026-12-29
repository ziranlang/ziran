// One side of tests/move.py: a window that sends or receives a running session.
import { print } from "ziran";
import { argv } from "ziran/process";
import {
  close,
  closePort,
  create,
  key,
  launch,
  moveSession,
  openPort,
  poll,
  receiveMessage,
  scrollOffset,
  search,
  sendMessage,
  startProgram,
  touchPort
} from "ziran/terminal";

const words = argv();
const role = words[words.length - 2];
const group = words[words.length - 1];
const pool = create();

function until(what: string, done: () => boolean): void {
  const end = Date.now() + 8000;
  while (!done()) {
    if (Date.now() > end) {
      throw new Error(`${role}: no ${what}`);
    }
  }
}

function shows(id: number, text: string): boolean {
  poll(pool, id);
  return (
    search(pool, id, text, -1, { restart: true, matchCase: true, wrap: true }) === 1
  );
}

function type(id: number, text: string): void {
  for (let i = 0; i < text.length; i++) {
    key(pool, id, text.charAt(i), 0, 0);
  }
  key(pool, id, "Enter", 0, 0);
}

function send(): number {
  const program = 'seq 300; echo ready; read a; echo "got $a in $PWD"; read b; exit 7';
  const id = launch(pool, "/bin/sh", "/usr", program, 1000, {});
  until("ready", () => shows(id, "ready"));
  return id;
}

if (role === "message") {
  print(sendMessage(group, "tabs \u2713") ? "accepted" : "nobody");
} else if (role === "start") {
  print(startProgram(["touch", "it's here"], group) || "started");
  print(startProgram(["/missing/program"], group) || "started");
} else if (role === "alone") {
  const id = send();
  if (moveSession(pool, id, group, "tab")) {
    throw new Error("nobody could take it");
  }
  type(id, "here");
  until("answer", () => shows(id, "got here in /usr"));
  print("kept");
} else if (role === "send" || role === "send-exit") {
  const id = send();
  print(moveSession(pool, id, group, "tab \u2713") ? "moved" : "refused");
  if (poll(pool, id) !== null) {
    throw new Error("the moved session is still here");
  }
  if (role === "send") {
    const end = Date.now() + 2500;
    while (Date.now() < end) {}
  }
} else if (role === "refuse") {
  const port = openPort(group);
  let texts = 0;
  if (!port) {
    throw new Error("no port");
  }
  print("listening");
  until("refusals", () => {
    if (
      receiveMessage(port, pool, (text) => {
        texts += text === "tabs \u2713" || text === "tab" ? 1 : 0;
        return false;
      })
    ) {
      throw new Error("took a refused message");
    }
    return texts === 2;
  });
  closePort(port);
  print("refused");
} else if (role === "receive" || role === "relay") {
  const port = openPort(group);
  if (!port) {
    throw new Error("no port");
  }
  touchPort(port);
  print("listening");
  let id = 0;
  until("message", () => {
    const message = receiveMessage(port, pool);
    if (message) {
      print(message.text);
      id = message.session;
    }
    return message !== null;
  });
  if (id && role === "relay") {
    print(moveSession(pool, id, group, "relayed") ? "moved" : "refused");
  } else if (id) {
    until(
      "history",
      () => (shows(id, "ready") && shows(id, "\n2\n")) || shows(id, "299")
    );
    type(id, "there");
    until("answer", () => shows(id, "got there in /usr"));
    type(id, "");
    let status = -1;
    until("exit", () => (status = poll(pool, id)?.status ?? -1) >= 0);
    print("status", status, scrollOffset(pool, id) > 0 ? "history" : "no history");
    close(pool, id);
  }
}
