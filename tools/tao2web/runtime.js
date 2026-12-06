// The browser host for Tao handler bytecode. Layout belongs to the browser.
const utf8 = new TextDecoder();

function format(text, slots, state, literalPercent = true) {
  let slot = 0;
  return text.replace(literalPercent ? /%%|%d/g : /%d/g, token => {
    if (token === "%%") return "%";
    if (slot >= slots.length) throw new Error("Tao: missing text slot");
    return String(state[slots[slot++]]);
  });
}

function execute(code, state, arg = 0) {
  const stack = [];
  let pc = 0;
  const byte = () => {
    if (pc >= code.length) throw new Error("Tao: truncated bytecode");
    return code[pc++];
  };
  const word = () => byte() | (byte() << 8);
  const pop = () => {
    if (!stack.length) throw new Error("Tao: stack underflow");
    return stack.pop();
  };
  const push = value => {
    if (stack.length >= 32) throw new Error("Tao: stack overflow");
    stack.push(value | 0);
  };
  const index = value => {
    if (value < 0 || value >= state.length)
      throw new Error("Tao: invalid state index");
    return value;
  };

  while (pc < code.length) {
    const op = byte();
    if (op === 0x01) push(byte() | (byte() << 8) | (byte() << 16) | (byte() << 24));
    else if (op === 0x02) push(state[index(byte())]);
    else if ([0x03, 0x04, 0x10, 0x11, 0x12].includes(op)) {
      const b = pop(), a = pop();
      if ((op === 0x11 || op === 0x12) && b === 0)
        throw new Error("Tao: division by zero");
      push(op === 0x03 ? a + b : op === 0x04 ? a - b :
        op === 0x10 ? Math.imul(a, b) : op === 0x11 ? Math.trunc(a / b) : a % b);
    } else if (op === 0x05) {
      const slot = index(byte());
      state[slot] = pop();
    } else if (op === 0x06) state[index(byte())]++;
    else if (op === 0x07) {
      const length = word();
      if (pc + length > code.length) throw new Error("Tao: truncated PRINT");
      const text = utf8.decode(Uint8Array.from(code.slice(pc, pc + length)));
      pc += length;
      const count = byte(), slots = [];
      for (let i = 0; i < count; i++) slots.push(index(byte()));
      console.log(format(text, slots, state, false));
    } else if (op === 0x08 || op === 0x09) {
      const target = word();
      if (target > code.length) throw new Error("Tao: invalid jump");
      if (op === 0x08 || pop() === 0) pc = target;
    } else if (op >= 0x0a && op <= 0x0f) {
      const b = pop(), a = pop();
      push(op === 0x0a ? a < b : op === 0x0b ? a <= b :
        op === 0x0c ? a > b : op === 0x0d ? a >= b :
        op === 0x0e ? a === b : a !== b);
    } else if (op === 0x13) push(!pop());
    else if (op === 0x14) push(-pop());
    else if (op === 0x15) push(Math.floor(Date.now() / 86400000));
    else if (op === 0x16 || op === 0x17) {
      const b = pop(), a = pop();
      push(op === 0x16 ? a !== 0 && b !== 0 : a !== 0 || b !== 0);
    } else if (op === 0x18) push(arg);
    else if (op === 0x19 || op === 0x1a) {
      const value = op === 0x1a ? pop() : 0;
      const offset = pop(), base = pop();
      if (base < 0 || offset < 0) throw new Error("Tao: invalid state index");
      const slot = index(base + offset);
      if (op === 0x19) push(state[slot]);
      else state[slot] = value;
    } else if (op === 0xff) return stack.length ? stack.at(-1) : 0;
    else throw new Error(`Tao: unknown opcode ${op}`);
  }
  throw new Error("Tao: missing END");
}

export function mount(model, root = document) {
  const state = Int32Array.from(model.state);
  const texts = new Map();
  const walker = document.createTreeWalker(root, NodeFilter.SHOW_COMMENT);
  for (let comment; (comment = walker.nextNode());) {
    const match = /^tao:text:(\d+)$/.exec(comment.data);
    if (match) {
      let text = comment.nextSibling;
      if (!text || text.nodeType !== Node.TEXT_NODE) {
        text = document.createTextNode("");
        comment.after(text);
      }
      texts.set(Number(match[1]), text);
    }
  }
  const bindings = model.bindings.map(binding => ({
    ...binding,
    element: root.querySelector(`[data-tao="${binding.id}"]`),
    textNode: texts.get(binding.id),
  }));
  function refresh() {
    for (const binding of bindings) {
      if (binding.text !== undefined) {
        if (!binding.textNode) throw new Error("Tao: missing text binding");
        const value = format(binding.text, binding.slots, state);
        if (binding.textNode.data !== value) binding.textNode.data = value;
      }
      if (binding.when) {
        if (!binding.element) throw new Error("Tao: missing visibility binding");
        binding.element.hidden = !execute(binding.when, state);
      }
    }
  }
  for (const binding of bindings) {
    if (binding.event === undefined) continue;
    const code = model.handlers[binding.event];
    if (!binding.element || !code) throw new Error("Tao: missing event binding");
    binding.element.addEventListener("click", () => {
      execute(code, state, binding.arg || 0);
      refresh();
    });
  }
  refresh();
}
