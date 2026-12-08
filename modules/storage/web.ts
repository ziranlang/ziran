function name(value: unknown): value is string {
  return (
    typeof value === "string" &&
    /^[A-Za-z0-9_.-]+$/.test(value) &&
    value !== "." &&
    value !== ".."
  );
}

export function prepare() {
  return {
    call: (input: string): string => {
      try {
        const request = JSON.parse(input);
        if (!request || !name(request.namespace) || !name(request.name)) {
          return JSON.stringify({ ok: false });
        }
        const key = `ziran:${request.namespace}:document:${request.name}`;
        if (request.op === "read") {
          const text = localStorage.getItem(key);
          return JSON.stringify({ ok: true, missing: text === null, text: text ?? "" });
        }
        if (request.op === "write" && typeof request.text === "string") {
          localStorage.setItem(key, request.text);
          return JSON.stringify({ ok: true });
        }
        if (request.op === "remove") {
          localStorage.removeItem(key);
          return JSON.stringify({ ok: true });
        }
      } catch {
        return JSON.stringify({ ok: false });
      }
      return JSON.stringify({ ok: false });
    },
    dispose: () => {}
  };
}
