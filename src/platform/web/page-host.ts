// What a program needs of its page, whichever engine runs it: text it prints, the
// time, stored data, dropped files and resources. A page of the WebAssembly engine
// loads only this. The TypeScript runner builds on it.
import type { ZxProgram } from "../../zx/format.ts";
import type { HostPause } from "./runtime.ts";

const dropLimit = 32;

// Keep browser File objects in the host. Portable code sees only paths, and
// a provider in the same VM can redeem each path once, even on a later frame.
export class FileDrops {
  private pending: File[] = [];
  private files = new Map<string, File>();

  add(files: FileList) {
    for (let i = 0; i < files.length && this.pending.length < dropLimit; i++) {
      this.pending.push(files[i]);
    }
  }

  poll(limit = dropLimit) {
    return this.pending.splice(0, limit).map((file) => this.mount(file));
  }

  mount(file: File) {
    if (this.files.size >= dropLimit) {
      this.files.delete(this.files.keys().next().value);
    }
    const id = crypto.getRandomValues(new Uint32Array(4)).join("-");
    const path = `/dropped/${id}/${file.name}`;
    this.files.set(path, file);
    return path;
  }

  take(path: string) {
    const file = this.files.get(path);
    this.files.delete(path);
    return file;
  }

  clear() {
    this.pending.length = 0;
    this.files.clear();
  }
}

type Data = string | number;
type Program = Pick<ZxProgram, "view" | "resources">;

export interface PageOptions {
  write?: PageHost["write"];
  writeError?: PageHost["writeError"];
  readInput?: PageHost["readInput"];
  ended?: PageHost["ended"];
  now?: PageHost["now"];
  readData?: PageHost["readData"];
  writeData?: PageHost["writeData"];
  callService?: PageHost["callService"];
  callValueService?: PageHost["callValueService"];
}

function storageKey(namespace: string, key: string) {
  if (typeof localStorage === "undefined") {
    throw Error("data host is unavailable");
  }
  return `ziran:${namespace}:main:${key}`;
}

export class PageHost<Image extends Program = Program> {
  program: Image;
  resources: any[] = [];
  readonly resourceURLs = new Map<number, string>();
  readonly drops = new FileDrops();
  onAsyncProgress?: () => void;
  viewport?: () => { width: number; height: number };
  callService?: (
    name: string,
    request: string
  ) => string | undefined | HostPause | Promise<string | undefined>;
  callValueService?: (name: string, request: unknown) => unknown;
  write: (text: string, kind?: "line" | "stream") => void;
  writeError?: (text: string) => void;
  // The next byte of standard input, or -1 at its end.
  readInput?: () => number;
  // The program ended itself with this status; its engine is closed.
  ended?: (status: number) => void;
  now: () => number;
  readData: (namespace: string, key: string, initial: Data) => Data;
  writeData: (namespace: string, key: string, value: Data) => void;
  protected stdoutLine = "";

  constructor(program: Image, host: PageOptions = {}) {
    this.program = program;
    this.callService = host.callService;
    this.callValueService = host.callValueService;
    this.write =
      host.write ??
      ((text, kind) => {
        if (kind === "stream") {
          this.stdoutLine += text;
          if (text !== "\n") {
            return;
          }
          text = this.stdoutLine.slice(0, -1);
          this.stdoutLine = "";
        }
        console.log(text);
      });
    this.writeError = host.writeError;
    this.readInput = host.readInput;
    this.ended = host.ended;
    this.now = host.now ?? (() => Date.now() / 1000);
    this.readData =
      host.readData ??
      ((namespace, key, initial) => {
        const place = storageKey(namespace, key);
        const raw = localStorage.getItem(place);
        if (raw === null) {
          return initial;
        }
        const value = JSON.parse(raw);
        if (typeof value !== typeof initial) {
          throw Error(`wrong data type for ${key}`);
        }
        return value;
      });
    this.writeData =
      host.writeData ??
      ((namespace, key, value) => {
        const place = storageKey(namespace, key);
        localStorage.setItem(place, JSON.stringify(value));
      });
  }

  resourceURL(index: number): string {
    const resource = this.program.resources?.[index];
    if (!resource) {
      throw Error("invalid resource reference");
    }
    let url = this.resourceURLs.get(index);
    if (!url) {
      url = URL.createObjectURL(
        new Blob([Uint8Array.from(resource.bytes)], { type: resource.mime })
      );
      this.resourceURLs.set(index, url);
    }
    return url;
  }

  resourceObject(index: number, mime: string): object {
    return (this.resources[index] ??= Object.defineProperty(
      { __ziranResource: index, mime },
      "url",
      { get: () => this.resourceURL(index) }
    ));
  }
}
