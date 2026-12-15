// Shared result collection for the platform parity programs. Every backend
// runs the same program, prints the same CASE lines to stdout and writes the
// same lines into the Files workspace, so the runner can compare outputs and
// pull the report from hosts without console access.

import { print } from "ziran";
import { workspace } from "../../../../modules/files/workspace";
import { decodeUtf8, encodeUtf8 } from "../../../../modules/text/utf8";

const checks: { id: string; status: string; detail: string }[] = [];

export function check(id: string, ok: boolean, detail: string): void {
  checks.push({ id, status: ok ? "pass" : "fail", detail });
}

/** Bounded turn loop that yields to async providers between observations. */
export async function settle(turns: number): Promise<void> {
  for (let i = 0; i < turns; i += 1) {
    await null;
  }

  return undefined;
}

/** Polls until a predicate holds or the bounded turn budget is spent. */
export async function until(ready: () => boolean, turns: number): Promise<boolean> {
  let spent = 0;

  while (!ready() && spent < turns) {
    await settle(1);
    spent += 1;
  }

  return ready();
}

export function reportLines(): string[] {
  return checks.map((entry) => `CASE ${entry.id} ${entry.status} ${entry.detail}`);
}

/** Prints every line, stores the report in the Files workspace and rewrites
 * it with the round-trip verdict so the file equals the console output. */
export async function finish(namespace: string): Promise<void> {
  const store = workspace(namespace);

  const write = (lines: string[]) => {
    const writer = store.create("report.txt", 65536);
    writer.write(encodeUtf8(`${lines.join("\n")}\n`));
    writer.finish();
  };

  const expected = [...reportLines(), "DONE"];
  write(expected);

  const reader = store.open("report.txt", 65536);
  const bytes: number[] = [];
  let offset = 0;

  for (;;) {
    const chunk = reader.read(offset, 8192);

    if (!chunk.length) {
      break;
    }

    for (const byte of chunk) {
      bytes.push(byte);
    }

    offset += chunk.length;
  }

  reader.close();
  const text = decodeUtf8(bytes);
  const matched = text !== undefined && text === `${expected.join("\n")}\n`;
  check(
    "harness-report-roundtrip",
    matched,
    "workspace report file equals the printed lines"
  );
  const final = [...reportLines(), "DONE"];
  write(final);

  for (const line of final) {
    print(line);
  }
}
