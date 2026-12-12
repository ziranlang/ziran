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
  if (loops.size + firstJump.size > 128) {
    return;
  }
  const root = { start: 0, end: code.length, labels: [] as number[] };
  const regions = [root];
  const before = Array.from({ length: code.length + 1 }, (): Label[] => []);
  const stack = [root];
  for (let pc = 0; pc <= code.length; pc++) {
    while (stack.length > 1 && stack.at(-1).end === pc) {
      stack.pop();
      before[pc].push({ kind: "endLoop", pc });
    }
    const parent = stack.at(-1);
    const from = firstJump.get(pc);
    if (from !== undefined) {
      // An edge entering the middle of a loop cannot be a structured break.
      if (from < parent.start) {
        return;
      }
      parent.labels.push(pc);
      before[pc].push({ kind: "endBlock", pc });
    }
    const end = loops.get(pc);
    if (end !== undefined) {
      if (end > parent.end) {
        return;
      }
      const loop = { start: pc, end, labels: [] };
      regions.push(loop);
      stack.push(loop);
    }
  }
  for (const region of regions.reverse()) {
    const { start, labels } = region;
    const breaks = labels.reverse().map((pc): Label => ({ kind: "block", pc }));
    if (region === root) {
      before[start].unshift(...breaks);
    } else {
      before[start].push({ kind: "loop", pc: start }, ...breaks);
    }
  }
  return { before, targets: new Set([...loops.keys(), ...firstJump.keys()]) };
}
