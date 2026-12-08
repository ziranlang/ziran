// The browser host for Ziran handler bytecode. Layout belongs to the browser.
const utf8 = new TextDecoder();

function format(text, slots, state, literalPercent = true) {
  let slot = 0;
  return text.replace(literalPercent ? /%%|%d/g : /%d/g, (token) => {
    if (token === "%%") {
      return "%";
    }
    if (slot >= slots.length) {
      throw new Error("Ziran: missing text slot");
    }
    return String(state[slots[slot++]]);
  });
}

function execute(
  code,
  state,
  arg = 0,
  modules = {},
  owner = null,
  args = [],
  depth = 0
) {
  if (depth >= 64) {
    throw new Error("Module call depth exceeded");
  }
  const locals = new Int32Array(32);
  const stack = [];
  let pc = 0;
  const byte = () => {
    if (pc >= code.length) {
      throw new Error("Ziran: truncated bytecode");
    }
    return code[pc++];
  };
  const word = () => byte() | (byte() << 8);
  const pop = () => {
    if (!stack.length) {
      throw new Error("Ziran: stack underflow");
    }
    return stack.pop();
  };
  const push = (value) => {
    if (stack.length >= 32) {
      throw new Error("Ziran: stack overflow");
    }
    stack.push(value | 0);
  };
  const index = (value) => {
    if (value < 0 || value >= state.length) {
      throw new Error("Ziran: invalid state index");
    }
    return value;
  };

  while (pc < code.length) {
    const op = byte();
    if (op === 0x01) {
      push(byte() | (byte() << 8) | (byte() << 16) | (byte() << 24));
    } else if (op === 0x02) {
      push(state[index(byte())]);
    } else if ([0x03, 0x04, 0x10, 0x11, 0x12].includes(op)) {
      const b = pop(),
        a = pop();
      if ((op === 0x11 || op === 0x12) && b === 0) {
        throw new Error("Ziran: division by zero");
      }
      push(
        op === 0x03
          ? a + b
          : op === 0x04
            ? a - b
            : op === 0x10
              ? Math.imul(a, b)
              : op === 0x11
                ? Math.trunc(a / b)
                : a % b
      );
    } else if (op === 0x05) {
      const slot = index(byte());
      state[slot] = pop();
    } else if (op === 0x06) {
      state[index(byte())]++;
    } else if (op === 0x07) {
      const length = word();
      if (pc + length > code.length) {
        throw new Error("Ziran: truncated PRINT");
      }
      const text = utf8.decode(Uint8Array.from(code.slice(pc, pc + length)));
      pc += length;
      const count = byte(),
        slots = [];
      for (let i = 0; i < count; i++) {
        slots.push(index(byte()));
      }
      console.log(format(text, slots, state, false));
    } else if (op === 0x08 || op === 0x09) {
      const target = word();
      if (target > code.length) {
        throw new Error("Ziran: invalid jump");
      }
      if (op === 0x08 || pop() === 0) {
        pc = target;
      }
    } else if (op >= 0x0a && op <= 0x0f) {
      const b = pop(),
        a = pop();
      push(
        op === 0x0a
          ? a < b
          : op === 0x0b
            ? a <= b
            : op === 0x0c
              ? a > b
              : op === 0x0d
                ? a >= b
                : op === 0x0e
                  ? a === b
                  : a !== b
      );
    } else if (op === 0x13) {
      push(!pop());
    } else if (op === 0x14) {
      push(-pop());
    } else if (op === 0x15) {
      push(Math.floor(Date.now() / 86400000));
    } else if (op === 0x16 || op === 0x17) {
      const b = pop(),
        a = pop();
      push(op === 0x16 ? a !== 0 && b !== 0 : a !== 0 || b !== 0);
    } else if (op === 0x18) {
      push(arg);
    } else if (op === 0x19 || op === 0x1a) {
      const value = op === 0x1a ? pop() : 0;
      const offset = pop(),
        base = pop();
      if (base < 0 || offset < 0) {
        throw new Error("Ziran: invalid state index");
      }
      const slot = index(base + offset);
      if (op === 0x19) {
        push(state[slot]);
      } else {
        state[slot] = value;
      }
    } else if (op === 0x1b) {
      const string = () => {
        const length = word();
        if (pc + length > code.length) {
          throw new Error("Truncated module call");
        }
        const value = utf8.decode(Uint8Array.from(code.slice(pc, pc + length)));
        pc += length;
        return value;
      };
      const alias = string(),
        name = string(),
        count = byte();
      if (stack.length < count) {
        throw new Error("Module argument underflow");
      }
      const identity = alias ? modules[owner]?.imports[alias] : owner;
      const fn = modules[identity]?.exports[name];
      if (!fn || (alias && !fn.public) || count !== fn.arity) {
        throw new Error("Invalid module export call");
      }
      const parameters = stack.splice(stack.length - count, count);
      push(execute(fn.code, state, 0, modules, identity, parameters, depth + 1));
    } else if (op === 0x1c) {
      const slot = byte();
      if (slot >= args.length) {
        throw new Error("Invalid module argument");
      }
      push(args[slot]);
    } else if (op === 0x1d || op === 0x1e) {
      const slot = byte();
      if (slot >= locals.length) {
        throw new Error("Invalid local variable");
      }
      if (op === 0x1d) {
        push(locals[slot]);
      } else {
        locals[slot] = pop();
      }
    } else if (op === 0x1f) {
      pop();
    } else if (op === 0x20) {
      const length = word();
      if (pc + length > code.length) {
        throw new Error("Truncated PRINT");
      }
      const text = utf8.decode(Uint8Array.from(code.slice(pc, pc + length)));
      pc += length;
      const count = byte();
      if (stack.length < count) {
        throw new Error("Print argument underflow");
      }
      const values = stack.splice(stack.length - count, count);
      console.log(
        format(
          text,
          values.map((_, i) => i),
          values
        )
      );
    } else if (op === 0xff) {
      return stack.length ? stack.at(-1) : 0;
    } else {
      throw new Error(`Ziran: unknown opcode ${op}`);
    }
  }
  throw new Error("Ziran: missing END");
}

export async function mount(model, root = document, modules = {}) {
  const state = Int32Array.from(model.state);
  const run = (code, arg = 0) => execute(code, state, arg, modules, model.module);
  let database;
  if (model.data?.length) {
    database = await new Promise((resolve, reject) => {
      const request = indexedDB.open("ziran:" + model.app, 1);
      request.onupgradeneeded = () => request.result.createObjectStore("values");
      request.onsuccess = () => resolve(request.result);
      request.onerror = () => reject(request.error);
    });
    await new Promise((resolve, reject) => {
      const transaction = database.transaction("values", "readonly");
      for (const field of model.data) {
        const request = transaction
          .objectStore("values")
          .get([model.instance, field.key]);
        request.onsuccess = () => {
          const value = request.result;
          if (value !== undefined) {
            if (!Number.isInteger(value) || value < -2147483648 || value > 2147483647) {
              transaction.abort();
              return;
            }
            state[field.slot] = value;
          }
        };
      }
      transaction.oncomplete = resolve;
      transaction.onabort = () =>
        reject(transaction.error || Error("Invalid stored application data"));
    });
  }
  const save = () =>
    !database
      ? Promise.resolve()
      : new Promise((resolve, reject) => {
          const transaction = database.transaction("values", "readwrite");
          for (const field of model.data) {
            transaction
              .objectStore("values")
              .put(state[field.slot], [model.instance, field.key]);
          }
          transaction.oncomplete = resolve;
          transaction.onabort = () => reject(transaction.error);
        });
  const texts = new Map();
  const walker = document.createTreeWalker(root, NodeFilter.SHOW_COMMENT);
  for (let comment; (comment = walker.nextNode());) {
    const match = /^ziran:text:([\w:]+)$/.exec(comment.data);
    if (match) {
      let text = comment.nextSibling;
      if (!text || text.nodeType !== Node.TEXT_NODE) {
        text = document.createTextNode("");
        comment.after(text);
      }
      texts.set(match[1], text);
    }
  }
  const bindings = model.bindings.map((binding) => ({
    ...binding,
    element: root.querySelector(`[data-ziran="${binding.id}"]`),
    textNode: texts.get(String(binding.id))
  }));
  function refresh() {
    for (const binding of bindings) {
      if (binding.text !== undefined) {
        if (!binding.textNode) {
          throw new Error("Ziran: missing text binding");
        }
        const value = format(binding.text, binding.slots, state);
        if (binding.textNode.data !== value) {
          binding.textNode.data = value;
        }
      }
      for (const attribute of binding.attributes || []) {
        if (!binding.element) {
          throw new Error("Ziran: missing attribute binding");
        }
        const value = run(attribute.code);
        if (attribute.boolean) {
          binding.element.toggleAttribute(attribute.name, value !== 0);
        } else {
          binding.element.setAttribute(
            attribute.name,
            attribute.flag ? String(value !== 0) : String(value)
          );
        }
      }
      if (binding.when) {
        if (!binding.element) {
          throw new Error("Ziran: missing visibility binding");
        }
        binding.element.hidden = !run(binding.when);
      }
    }
  }
  let updates = Promise.resolve();
  for (const binding of bindings) {
    if (binding.event === undefined) {
      continue;
    }
    const code = model.handlers[binding.event];
    if (!binding.element || !code) {
      throw new Error("Ziran: missing event binding");
    }
    binding.element.addEventListener("click", () => {
      updates = updates.then(async () => {
        run(code, binding.arg || 0);
        refresh();
        await save();
      });
      updates.catch((error) => {
        throw error;
      });
    });
  }
  refresh();
}
