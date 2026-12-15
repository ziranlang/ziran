import { OP } from "../../zx/format.ts";

export type Label = { kind: "block" | "endBlock" | "loop" | "endLoop"; pc: number };

// Turn the branches of a reducible ZX function into structured control flow. Each
// backward edge continues a loop. Each forward edge breaks a block ending at
// its destination, opened in the innermost loop containing that destination.
export function blocks(code: number[][]) {
  const loops = new Map<number, number>();
  const firstJump = new Map<number, number>();
  for (const [pc, [op, a, b]] of code.entries()) {
    if (op !== OP.JUMP && op !== OP.BRANCH) {
      continue;
    }
    const target = op === OP.JUMP ? a : b;
    if (target <= pc) {
      loops.set(target, pc + 1);
    } else if (!firstJump.has(target)) {
      firstJump.set(target, pc);
    }
  }
  // A long sequence of independent branches need not create a deeply nested
  // JS or Wasm function. Close intervals in program order and open each block
  // at its earliest jump, including any sibling it would otherwise cross.
  type Range = { start: number; end: number };
  const region = (start: number, end: number) => ({
    start,
    end,
    siblings: [] as Range[]
  });
  const stack = [region(0, code.length)];
  const before = Array.from({ length: code.length + 1 }, (): Label[] => []);
  const opens = new Map<number, Label[]>();
  function close(start: number, end: number, loop: boolean) {
    const siblings = stack.at(-1).siblings;
    if (!loop) {
      while (siblings.length && siblings.at(-1).end > start) {
        start = Math.min(start, siblings.pop().start);
      }
    }
    siblings.push({ start, end });
    const labels = opens.get(start) ?? [];
    labels.push(loop ? { kind: "loop", pc: start } : { kind: "block", pc: end });
    opens.set(start, labels);
    before[end].push({ kind: loop ? "endLoop" : "endBlock", pc: end });
  }
  for (let pc = 0; pc <= code.length; pc++) {
    while (stack.length > 1 && stack.at(-1).end === pc) {
      close(stack.pop().start, pc, true);
    }
    const parent = stack.at(-1);
    const from = firstJump.get(pc);
    if (from !== undefined) {
      // An edge entering the middle of a loop cannot be a structured break.
      if (from < parent.start) {
        return;
      }
      close(from, pc, false);
    }
    const end = loops.get(pc);
    if (end !== undefined) {
      if (end > parent.end) {
        return;
      }
      stack.push(region(pc, end));
    }
  }
  let depth = 0;
  for (let pc = 0; pc <= code.length; pc++) {
    depth -= before[pc].length;
    const labels = opens.get(pc);
    if (labels) {
      depth += labels.length;
      if (depth > 128) {
        return;
      }
      before[pc].push(...labels.reverse());
    }
  }
  return { before, targets: new Set([...loops.keys(), ...firstJump.keys()]) };
}
