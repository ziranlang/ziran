// Each invocation is offered to one lock owner before its request is sent.
// Ownership may move between tabs, but an outstanding request never follows it.
const INVOCATION_MS = 8_000;
const INVOCATION_LIMIT = 32;
const SEEN_LIMIT = 128;
const token = /^[0-9a-f-]{36}$/;

export const liveUnavailable = JSON.stringify({ state: "unavailable" });

export interface LiveTarget {
  id: string;
  api: number;
  revision: string;
  contract: string;
  version: number;
}

interface Address {
  invocation: string;
  expires: number;
}

type Message = Address &
  (
    | { kind: "locate"; target: LiveTarget }
    | { kind: "offer"; owner: string }
    | {
        kind: "request";
        owner: string;
        target: LiveTarget;
        request: string;
        foreground: boolean;
      }
    | { kind: "reply"; owner: string; reply?: string }
  );

interface Invocation extends Address {
  target: LiveTarget;
  request: string;
  foreground: boolean;
  owner?: string;
  verifying?: boolean;
  reply?: string;
  timer: ReturnType<typeof setTimeout>;
}

interface Provider {
  id: string;
  revision: string;
  stop: AbortController;
  owner?: string;
  release?: () => void;
  seen: Map<string, number>;
  call(request: string): string | undefined;
  setServing(active: boolean): void;
}

export class LiveApps {
  private channel?: BroadcastChannel;
  private provider?: Provider;
  private invocations = new Map<string, Invocation>();

  constructor(
    private matches: (target: LiveTarget) => boolean,
    private verify: (
      target: LiveTarget,
      expires: number,
      accept: () => void
    ) => Promise<void>,
    private boundedMessage: (value: unknown) => value is string
  ) {}

  private connect(): boolean {
    if (typeof BroadcastChannel === "undefined" || !navigator.locks) {
      return false;
    }
    if (!this.channel) {
      this.channel = new BroadcastChannel("ziran-apps-live-v1");
      this.channel.onmessage = ({ data }) => this.receive(data);
    }
    return true;
  }

  bind(
    id: string,
    revision: string,
    ready: () => boolean,
    call: Provider["call"],
    setServing: Provider["setServing"]
  ): void {
    if (this.provider?.id === id && this.provider.revision === revision) {
      return;
    }
    this.unbind();
    if (!this.connect()) {
      return;
    }
    const stop = new AbortController();
    const provider: Provider = {
      id,
      revision,
      stop,
      seen: new Map(),
      call,
      setServing
    };
    this.provider = provider;
    void navigator.locks
      .request(`ziran-apps:live:${id}`, { signal: stop.signal }, async () => {
        if (this.provider !== provider || !ready()) {
          return;
        }
        provider.owner = crypto.randomUUID();
        provider.setServing(true);
        await new Promise<void>((resolve) => (provider.release = resolve));
      })
      .catch(() => {})
      .finally(() => {
        if (this.provider === provider) {
          this.unbind();
        }
      });
  }

  unbind(): void {
    const provider = this.provider;
    this.provider = undefined;
    if (provider) {
      provider.stop.abort();
      if (provider.owner) {
        provider.setServing(false);
      }
      provider.release?.();
    }
  }

  start(target: LiveTarget, request: string, foreground: boolean): string {
    this.prune();
    if (this.invocations.size >= INVOCATION_LIMIT || !this.connect()) {
      return liveUnavailable;
    }
    const invocation = crypto.randomUUID();
    const expires = Date.now() + INVOCATION_MS;
    const timer = setTimeout(() => this.remove(invocation), INVOCATION_MS);
    this.invocations.set(invocation, {
      invocation,
      expires,
      target,
      request,
      foreground,
      timer
    });
    this.send({ kind: "locate", invocation, expires, target });
    return this.pending(invocation);
  }

  poll(invocation: unknown): string {
    this.prune();
    const attempt = typeof invocation === "string" && this.invocations.get(invocation);
    if (!attempt) {
      return liveUnavailable;
    }
    if (attempt.reply !== undefined) {
      this.remove(attempt.invocation);
      return JSON.stringify({ state: "done", reply: attempt.reply });
    }
    return this.pending(attempt.invocation);
  }

  dispose(): void {
    this.unbind();
    for (const invocation of this.invocations.keys()) {
      this.remove(invocation);
    }
    this.channel?.close();
    this.channel = undefined;
  }

  private pending(invocation: string): string {
    return JSON.stringify({ state: "pending", invocation });
  }

  private prune(): void {
    const now = Date.now();
    for (const [invocation, attempt] of this.invocations) {
      if (attempt.expires <= now || !this.matches(attempt.target)) {
        this.remove(invocation);
      }
    }
  }

  private remove(invocation: string): void {
    clearTimeout(this.invocations.get(invocation)?.timer);
    this.invocations.delete(invocation);
  }

  private send(message: Message): void {
    this.channel?.postMessage(message);
    // BroadcastChannel excludes its sender. The caller can also be the owner.
    queueMicrotask(() => this.receive(message));
  }

  private receive(message: Message): void {
    const now = Date.now();
    if (
      !message ||
      typeof message.invocation !== "string" ||
      !token.test(message.invocation) ||
      !Number.isSafeInteger(message.expires) ||
      message.expires <= now ||
      message.expires > now + INVOCATION_MS
    ) {
      return;
    }
    const { invocation, expires } = message;
    if (message.kind === "offer" || message.kind === "reply") {
      const attempt = this.invocations.get(invocation);
      if (!attempt || attempt.expires !== expires || !this.matches(attempt.target)) {
        return;
      }
      if (message.kind === "offer") {
        if (
          !attempt.owner &&
          typeof message.owner === "string" &&
          token.test(message.owner)
        ) {
          attempt.owner = message.owner;
          this.send({
            kind: "request",
            invocation,
            expires,
            owner: message.owner,
            target: attempt.target,
            request: attempt.request,
            foreground: attempt.foreground
          });
          attempt.request = "";
        }
      } else if (
        attempt.owner &&
        attempt.owner === message.owner &&
        !attempt.verifying
      ) {
        attempt.verifying = true;
        void this.verify(attempt.target, expires, () => {
          if (
            this.invocations.get(invocation) === attempt &&
            expires > Date.now() &&
            this.boundedMessage(message.reply)
          ) {
            attempt.reply = message.reply;
          }
        }).finally(() => {
          if (attempt.reply === undefined) {
            this.remove(invocation);
          }
        });
      }
      return;
    }
    if (message.kind !== "locate" && message.kind !== "request") {
      return;
    }
    const provider = this.provider;
    const owner = provider?.owner;
    const target = message.target;
    if (
      !owner ||
      target?.id !== provider.id ||
      target.revision !== provider.revision ||
      !this.matches(target)
    ) {
      return;
    }
    if (message.kind === "locate") {
      this.send({ kind: "offer", invocation, expires, owner });
      return;
    }
    if (message.owner !== owner || !this.boundedMessage(message.request)) {
      return;
    }
    for (const [seen, deadline] of provider.seen) {
      if (deadline <= now) {
        provider.seen.delete(seen);
      }
    }
    if (provider.seen.has(invocation) || provider.seen.size >= SEEN_LIMIT) {
      return;
    }
    provider.seen.set(invocation, expires);
    let reply: string | undefined;
    void this.verify(target, expires, () => {
      if (this.provider === provider && expires > Date.now()) {
        reply = provider.call(message.request);
        if (message.foreground === true && reply !== undefined) {
          try {
            if (JSON.parse(reply)?.status === "ok") {
              window.focus();
            }
          } catch {
            // An opaque provider reply carries no request to change focus.
          }
        }
      }
    }).then(() => {
      if (this.provider === provider && expires > Date.now()) {
        this.send({ kind: "reply", invocation, expires, owner, reply });
      }
    });
  }
}
