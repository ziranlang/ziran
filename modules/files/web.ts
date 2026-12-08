// Optional browser host provider; guest code has no DOM or file handle access.
export function prepare() {
  type Job = {
    id: number;
    cancelled: boolean;
    result?: object;
    input?: HTMLInputElement;
    writer?: any;
    editor?: AbortController;
  };
  const pick = (globalThis as any).ziranPickText;
  let next = 0,
    job: Job | undefined,
    closed = false;
  const error = (error: string) => ({ state: "error", error });
  const bytes = (text: string) => new TextEncoder().encode(text);
  const text = (v: any, max: number, nul = false) =>
    typeof v === "string" &&
    bytes(v).length <= max &&
    new TextDecoder("utf-8", { ignoreBOM: true }).decode(bytes(v)) === v &&
    (nul || !v.includes("\0"));
  function valid(q: any): boolean {
    if (
      !text(q.title, 256) ||
      !q.title ||
      !text(q.confirm, 256) ||
      !q.confirm ||
      !text(q.cancel, 256) ||
      !q.cancel ||
      !Array.isArray(q.types) ||
      q.types.length < 1 ||
      q.types.length > 8 ||
      !q.types.every(
        (v: any) =>
          typeof v === "string" &&
          v.length <= 127 &&
          /^[a-z0-9!#$&^_.+*\-]+\/[a-z0-9!#$&^_.+*\-]+$/i.test(v)
      )
    ) {
      return false;
    }
    return q.op === "open"
      ? Number.isInteger(q.maxBytes) && q.maxBytes >= 1 && q.maxBytes <= 1048576
      : text(q.name, 255) &&
          !!q.name &&
          ![".", ".."].includes(q.name) &&
          !/[\x00-\x1f\x7f/\\]/.test(q.name) &&
          text(q.text, 1048576, true);
  }
  function settle(t: Job, result: object) {
    t.input?.remove();
    t.input = undefined;
    t.writer = undefined;
    if (job !== t) {
      return;
    }
    if (t.cancelled || closed) {
      job = undefined;
    } else {
      t.result = result;
    }
  }
  function failure(e: any): object {
    return e?.name === "AbortError"
      ? { state: "cancelled" }
      : error(
          ["SecurityError", "NotAllowedError"].includes(e?.name) ? "permission" : "io"
        );
  }
  async function editor(q: any, t: Job) {
    t.editor = new AbortController();
    try {
      settle(t, await pick(q, t.editor.signal));
    } catch (e) {
      settle(t, failure(e));
    } finally {
      q.text = "";
    }
  }
  function open(q: any, t: Job) {
    const input = (t.input = document.createElement("input"));
    input.type = "file";
    input.accept = q.types.join(",");
    input.hidden = true;
    input.addEventListener("cancel", () => settle(t, { state: "cancelled" }), {
      once: true
    });
    input.addEventListener(
      "change",
      () =>
        void (async () => {
          try {
            const file = input.files?.[0];
            if (!file) {
              settle(t, { state: "cancelled" });
              return;
            }
            if (file.size > q.maxBytes) {
              settle(t, error("size"));
              return;
            }
            const data = await file.slice(0, q.maxBytes + 1).arrayBuffer();
            if (data.byteLength > q.maxBytes) {
              settle(t, error("size"));
              return;
            }
            let contents: string;
            try {
              contents = new TextDecoder("utf-8", {
                fatal: true,
                ignoreBOM: true
              }).decode(data);
            } catch {
              settle(t, error("utf8"));
              return;
            }
            settle(t, { state: "done", name: file.name, text: contents });
          } catch (e) {
            settle(t, failure(e));
          }
        })(),
      { once: true }
    );
    document.body.append(input);
    try {
      input.click();
    } catch (e) {
      settle(t, failure(e));
    }
  }
  async function save(q: any, t: Job) {
    try {
      const handle = await (window as any).showSaveFilePicker({
        suggestedName: q.name
      });
      if (t.cancelled || closed) {
        return;
      }
      const writer = (t.writer = await handle.createWritable());
      if (t.cancelled || closed) {
        await writer.abort();
        return;
      }
      await writer.write(bytes(q.text));
      if (t.cancelled || closed) {
        await writer.abort();
        return;
      }
      await writer.close();
      settle(t, { state: "done", name: handle.name, text: "" });
    } catch (e) {
      settle(t, failure(e));
    } finally {
      q.text = "";
      if ((t.cancelled || closed) && job === t) {
        job = undefined;
      }
    }
  }
  return {
    call(request: string): string {
      let q: any, result: object;
      try {
        if (request.length > 6300000) {
          return JSON.stringify(error("request"));
        }
        q = JSON.parse(request);
      } catch {
        return JSON.stringify(error("request"));
      }
      if (closed) {
        result = error("closed");
      } else if (q?.op === "open" || q?.op === "save") {
        if (!valid(q)) {
          result = error("request");
        } else if (job) {
          result = error("busy");
        } else if (next === 2147483647) {
          result = error("capacity");
        } else if (
          typeof pick !== "function" &&
          q.op === "save" &&
          typeof (window as any).showSaveFilePicker !== "function"
        ) {
          result = error("unavailable");
        } else {
          const t: Job = { id: ++next, cancelled: false };
          job = t;
          if (typeof pick === "function") {
            void editor(q, t);
          } else if (q.op === "open") {
            open(q, t);
          } else {
            void save(q, t);
          }
          result = { state: "started", id: t.id };
        }
      } else if (
        !["poll", "cancel"].includes(q?.op) ||
        !Number.isInteger(q.id) ||
        q.id < 1 ||
        q.id > 2147483647
      ) {
        result = error("request");
      } else if (!job || job.id !== q.id || job.cancelled) {
        result = error("unknown");
      } else if (q.op === "cancel") {
        const t = job;
        t.cancelled = true;
        if (t.result) {
          job = undefined;
        }
        t.editor?.abort();
        if (t.writer) {
          void t.writer.abort().catch(() => {});
        }
        result = { state: "cancelled" };
      } else if (job.result) {
        result = job.result;
        job = undefined;
      } else {
        result = { state: "pending" };
      }
      return JSON.stringify(result);
    },
    dispose() {
      closed = true;
      if (job) {
        job.cancelled = true;
        job.editor?.abort();
        job.input?.remove();
        if (job.writer) {
          void job.writer.abort().catch(() => {});
        }
        job = undefined;
      }
    }
  };
}
