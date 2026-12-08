import { argon2idAsync } from "@noble/hashes/argon2.js";

export function prepare() {
  let disposed = false,
    next = 0;
  let job:
    { id: number; cancelled: boolean; finished: boolean; result?: object } | undefined;
  const error = (error: string) => ({ state: "error", error });
  const integer = (n: unknown, min: number, max: number) =>
    typeof n === "number" && Number.isInteger(n) && n >= min && n <= max;
  function bytes(value: unknown, min: number, max: number): Uint8Array | undefined {
    if (
      typeof value !== "string" ||
      !integer(value.length / 2, min, max) ||
      !/^[a-f0-9]*$/i.test(value)
    ) {
      return;
    }
    const out = new Uint8Array(value.length / 2);
    for (let i = 0; i < out.length; i++) {
      out[i] = parseInt(value.slice(i * 2, i * 2 + 2), 16);
    }
    return out;
  }
  async function derive(
    q: any,
    password: Uint8Array,
    salt: Uint8Array,
    current: NonNullable<typeof job>
  ) {
    let output: Uint8Array | undefined;
    try {
      // Yield between short chunks; the provider remains busy until cleanup,
      // including after cancellation. Never retain an abandoned completion.
      await new Promise((resolve) => setTimeout(resolve, 0));
      if (current.cancelled) {
        return;
      }
      output = await argon2idAsync(password, salt, {
        m: q.memoryKiB,
        t: q.passes,
        p: q.lanes,
        dkLen: q.length,
        version: 0x13,
        maxmem: 67108864,
        asyncTick: 8,
        onProgress() {
          if (current.cancelled) {
            throw Error("cancelled");
          }
        }
      });
      if (!current.cancelled) {
        let hex = "";
        for (const byte of output) {
          hex += byte.toString(16).padStart(2, "0");
        }
        current.result = { state: "done", hex };
      }
    } catch {
      if (!current.cancelled) {
        current.result = error("crypto");
      }
    } finally {
      output?.fill(0);
      password.fill(0);
      salt.fill(0);
      current.finished = true;
    }
  }
  function invoke(request: string): object {
    if (disposed) {
      return error("unavailable");
    }
    let q: any;
    try {
      if (typeof request !== "string" || request.length > 2048) {
        return error("request");
      }
      q = JSON.parse(request);
    } catch {
      return error("request");
    }
    if (!q || typeof q !== "object" || Array.isArray(q)) {
      return error("request");
    }
    if (q.op === "start") {
      if (
        !integer(q.lanes, 1, 4) ||
        !integer(q.memoryKiB, 8 * q.lanes, 65536) ||
        !integer(q.passes, 1, 10) ||
        q.memoryKiB * q.passes > 196608 ||
        !integer(q.length, 16, 64)
      ) {
        return error("request");
      }
      const password = bytes(q.password, 0, 511),
        salt = bytes(q.salt, 8, 64);
      if (!password || !salt) {
        password?.fill(0);
        return error("request");
      }
      q.password = "";
      if (job?.cancelled && job.finished) {
        job = undefined;
      }
      if (job || next === 2147483647) {
        password.fill(0);
        return error("busy");
      }
      job = { id: ++next, cancelled: false, finished: false };
      void derive(q, password, salt, job);
      return { state: "started", id: job.id };
    }
    if ((q.op !== "poll" && q.op !== "cancel") || !integer(q.id, 1, 2147483647)) {
      return error("request");
    }
    if (!job || job.cancelled || job.id !== q.id) {
      return error("unknown");
    }
    if (q.op === "cancel") {
      job.cancelled = true;
      job.result = undefined;
      return { state: "cancelled" };
    }
    if (!job.finished) {
      return { state: "pending" };
    }
    const result = job.result || error("crypto");
    job = undefined;
    return result;
  }
  return {
    call: (request: string) => JSON.stringify(invoke(request)),
    dispose() {
      disposed = true;
      if (job) {
        job.cancelled = true;
        job.result = undefined;
      }
    }
  };
}
