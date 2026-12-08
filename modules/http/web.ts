// Browser host provider. This file uses browser APIs, outside the checked guest.
export function prepare() {
  let next = 0;
  const transfers = new Map<
    number,
    {
      controller: AbortController;
      result?: object;
      timer?: ReturnType<typeof setTimeout>;
    }
  >();
  const error = (error: string) => ({ state: "error", error });
  function valid(q: any): boolean {
    if (
      !q ||
      !["GET", "POST", "PUT", "DELETE", "HEAD", "OPTIONS"].includes(q.method) ||
      typeof q.url !== "string" ||
      !/^https?:\/\//.test(q.url) ||
      q.url.length > 8192 ||
      /[\x00-\x20\x7f-\uffff#\\]/.test(q.url) ||
      typeof q.body !== "string" ||
      new TextEncoder().encode(q.body).length > 1048576 ||
      (["GET", "HEAD"].includes(q.method) && q.body !== "") ||
      !Number.isInteger(q.timeout) ||
      q.timeout < 1 ||
      q.timeout > 120000 ||
      !Number.isInteger(q.maxBytes) ||
      q.maxBytes < 1 ||
      q.maxBytes > 5242880 ||
      !Array.isArray(q.headers) ||
      q.headers.length > 32
    ) {
      return false;
    }
    try {
      const u = new URL(q.url);
      if (u.username || u.password || !u.host) {
        return false;
      }
    } catch {
      return false;
    }
    return q.headers.every(
      (h: any) =>
        h &&
        typeof h.name === "string" &&
        /^[!#$%&'*+.^_`|~0-9a-z-]{1,128}$/i.test(h.name) &&
        !/^(host|content-length|connection|transfer-encoding|accept-encoding|cookie|origin|referer|user-agent|sec-.*|proxy-.*)$/i.test(
          h.name
        ) &&
        typeof h.value === "string" &&
        h.value.length <= 8192 &&
        !/[^\t\x20-\x7e]/.test(h.value)
    );
  }
  async function transfer(q: any, t: any) {
    try {
      const response = await fetch(q.url, {
        method: q.method,
        headers: q.headers.map((h: any) => [h.name, h.value]),
        body: ["GET", "HEAD"].includes(q.method) ? undefined : q.body,
        signal: t.controller.signal,
        redirect: "manual",
        credentials: "omit",
        referrerPolicy: "no-referrer",
        cache: "no-store"
      });
      if (response.status < 200 || response.status > 599) {
        t.result ??= error("network");
        return;
      }
      const reader = response.body?.getReader(),
        chunks: Uint8Array[] = [];
      let length = 0;
      if (reader) {
        try {
          while (true) {
            const part = await reader.read();
            if (part.done) {
              break;
            }
            if (part.value.length > q.maxBytes - length) {
              t.result ??= error("size");
              await reader.cancel();
              return;
            }
            chunks.push(part.value);
            length += part.value.length;
          }
        } finally {
          reader.releaseLock();
        }
      }
      const bytes = new Uint8Array(length);
      let at = 0;
      for (const chunk of chunks) {
        bytes.set(chunk, at);
        at += chunk.length;
      }
      let body: string;
      try {
        body = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true }).decode(bytes);
      } catch {
        t.result ??= error("utf8");
        return;
      }
      t.result ??= { state: "done", status: response.status, body };
    } catch {
      t.result ??= error("network");
    } finally {
      clearTimeout(t.timer);
    }
  }
  return {
    call(request: string): string {
      let q: any;
      try {
        if (request.length > 8388608) {
          return JSON.stringify(error("request"));
        }
        q = JSON.parse(request);
      } catch {
        return JSON.stringify(error("request"));
      }
      let result: object;
      if (q?.op === "start") {
        if (!valid(q)) {
          result = error("request");
        } else if (transfers.size >= 8 || next === 2147483647) {
          result = error("capacity");
        } else {
          const id = ++next,
            t: any = { controller: new AbortController() };
          transfers.set(id, t);
          t.timer = setTimeout(() => {
            t.result ??= error("timeout");
            t.controller.abort();
          }, q.timeout);
          void transfer(q, t);
          result = { state: "started", id };
        }
      } else if (
        !["poll", "cancel"].includes(q?.op) ||
        !Number.isInteger(q.id) ||
        q.id < 1 ||
        q.id > 2147483647
      ) {
        result = error("request");
      } else {
        const t = transfers.get(q.id);
        if (!t) {
          result = error("unknown");
        } else if (q.op === "cancel") {
          clearTimeout(t.timer);
          t.controller.abort();
          transfers.delete(q.id);
          result = { state: "cancelled" };
        } else if (t.result) {
          result = t.result;
          transfers.delete(q.id);
        } else {
          result = { state: "pending" };
        }
      }
      return JSON.stringify(result);
    },
    dispose() {
      for (const t of transfers.values()) {
        clearTimeout(t.timer);
        t.controller.abort();
      }
      transfers.clear();
    }
  };
}
