// The pinned upstream libraries run the same inputs as the C workloads in
// xterm.h and marked.h. Keep both sides' text generation identical.
import headless from "@xterm/headless";
import { marked } from "marked";

const WARMUP = 3;
const SAMPLES = 20;
const SAMPLE_MS = 40;

// An edit workload ends each sample on an odd count, like its C counterpart,
// so successive samples leave alternating documents.
async function sample(step, report, alternate = false) {
  for (let index = -WARMUP; index < SAMPLES; index++) {
    let steps = 0;
    let elapsed = 0;
    const start = performance.now();
    do {
      await step();
      steps++;
      elapsed = performance.now() - start;
    } while (index >= 0 && (elapsed < SAMPLE_MS || (alternate && steps % 2 === 0)));
    if (index >= 0) {
      console.log(JSON.stringify(report(elapsed / steps, steps)));
    }
  }
}

async function markedFull() {
  let before = "# Journal\n\n";
  let after = "";
  for (let i = 0; i < 12; i++) {
    before += `Part ${i} has **bold** text and [a link](https://ziran-lang.org/).\n\n`;
    after += `Section ${i} has \`code\`, *emphasis* and 界.\n\n`;
  }
  const first = `${before}The **old** paragraph.\n\n${after}`;
  const second = `${before}The **new** paragraph.\n\n${after}`;
  let edit = 0;
  let html = "";
  await sample(
    () => {
      html = marked.parse(edit++ % 2 ? first : second);
    },
    (ms, steps) => ({ ms, steps, output: html }),
    true
  );
}

async function markedParse() {
  let source = "# Field manual\n\n";
  for (let i = 0; i < 40; i++) {
    source +=
      `## Section ${i}\n\nParagraph ${i}` +
      ` has **strong**, _emphasis_, \`code\`, a [link](https://example.org/${i}` +
      `) and ~~deleted~~ text.\nIts second line cites <https://example.com/${i}` +
      `> and a [reference][ref${i % 7}].\n\n` +
      `- item one\n- item two with *emphasis*\n  - nested item ${i}` +
      "\n- [x] task item\n\n> Quote line one\n> quote line two\n\n" +
      `\`\`\`js\nconst value = ${i};\n\`\`\`\n\n| Name | Value |\n|------|------:|\n| a${i}` +
      ` | ${i} |\n| b | 2 |\n\n1. first\n2. second\n\n---\n\n`;
  }
  for (let i = 0; i < 7; i++) {
    source += `[ref${i}]: https://example.org/ref${i} "Title ${i}"\n`;
  }
  const bytes = Buffer.byteLength(source);
  let html = "";
  await sample(
    () => {
      html = marked.parse(source);
    },
    (ms, steps) => ({ ms, steps, bytes })
  );
  console.log(JSON.stringify({ output: html }));
}

async function xtermOutput() {
  const terminal = new headless.Terminal({
    cols: 80,
    rows: 24,
    allowProposedApi: true
  });
  let chunk = "";
  for (let i = 0; i < 200; i++) {
    chunk +=
      `\x1b[38;5;${i % 256}m${i}\x1b[0m the quick brown fox ` +
      `jumps over the lazy dog \x1b[1;4m${(i * 7919) % 100000}` +
      "\x1b[0m 界面 done\r\n";
  }
  // xterm.js parses asynchronously. The callback runs once the chunk is in the buffer.
  const bytes = Buffer.byteLength(chunk);
  await sample(
    () => new Promise((resolve) => terminal.write(chunk, resolve)),
    (ms, steps) => ({ ms, steps, bytes })
  );
  const buffer = terminal.buffer.active;
  const screen = [];
  for (let y = 0; y < 24; y++) {
    screen.push(buffer.getLine(buffer.baseY + y).translateToString(true));
  }
  console.log(
    JSON.stringify({
      output: {
        screen,
        cursorX: buffer.cursorX,
        cursorY: buffer.cursorY,
        length: buffer.length
      }
    })
  );
  terminal.dispose();
}

const workloads = {
  "marked-full": markedFull,
  "marked-parse": markedParse,
  "xterm-output": xtermOutput
};
const workload = workloads[process.argv[2]];
if (!workload) {
  throw Error(`Use one of ${Object.keys(workloads).join(", ")}`);
}
await workload();
