import * as fs from "node:fs";
import { createRequire } from "node:module";
import { getSystemErrorName } from "node:util";

// The host ships these calls beside the worker. Node does not expose pipe2,
// openat2 or synchronous waitpid in its filesystem and child process APIs.
function descriptorOps() {
  return createRequire(import.meta.url)("./descriptors.node");
}

export function nodeChildRequest(input: unknown) {
  const r = input as {
    child: string;
    pid: number;
    path: string;
    args: string[];
    env: string[];
    cwd: string;
  };
  if (r.child === "breakpoint") {
    process.kill(process.pid, "SIGTRAP");
    return [0, 0];
  }
  if (r.child === "start") {
    return descriptorOps().start(r.path, r.args, r.env, r.cwd);
  }
  if (r.child === "wait") {
    return descriptorOps().wait(r.pid);
  }
  throw Error("Unknown child operation");
}

// Use the process value service's {value} / {error} protocol on Node hosts.
type Request = {
  file: string;
  path: string;
  to: string;
  flags: number | string;
  mode: number;
  fd: number;
  data: Uint8Array;
  length: number;
  position?: number;
  recursive: boolean;
  force: boolean;
  uid: number;
  gid: number;
  atime: number;
  mtime: number;
  atimeNs: number;
  mtimeNs: number;
};

function perform(r: Request): unknown {
  const p = r.path;
  switch (r.file) {
    case "pipe":
    case "beneath": {
      const d = descriptorOps();
      const [status, ...fds] = r.file === "pipe" ? d.pipe() : d.beneath(r.fd, p);
      if (status) {
        throw Object.assign(Error(r.file), {
          code: getSystemErrorName(-status),
          errno: -status,
          syscall: r.file,
          path: p
        });
      }
      return r.file === "pipe" ? fds : fds[0];
    }
    case "chdir":
      return process.chdir(p);
    case "realpath":
      return fs.realpathSync.native(p);
    case "open":
      return fs.openSync(p, r.flags, r.mode);
    case "read":
      return Uint8Array.from(fs.readFileSync(p));
    case "write":
      return fs.writeFileSync(p, r.data, { flag: String(r.flags), mode: r.mode });
    case "fd:read": {
      const b = Buffer.alloc(r.length);
      const n = fs.readSync(r.fd, b, 0, b.length, r.position ?? null);
      return Uint8Array.from(b.subarray(0, n));
    }
    case "fd:write":
      return fs.writeSync(r.fd, r.data, 0, r.length, r.position ?? null);
    case "fd:close":
      return fs.closeSync(r.fd);
    case "fd:fsync":
      return fs.fsyncSync(r.fd);
    case "fd:fstat":
      return fs.fstatSync(r.fd);
    case "mkdir":
      return fs.mkdirSync(p, { mode: r.mode, recursive: r.recursive });
    case "chmod":
      return fs.chmodSync(p, r.mode);
    case "chown":
      return fs.chownSync(p, r.uid, r.gid);
    case "lchown":
      return fs.lchownSync(p, r.uid, r.gid);
    case "utimens": {
      const old = fs.statSync(p);
      return fs.utimesSync(
        p,
        r.atimeNs === -1 ? old.atimeMs / 1000 : r.atime + r.atimeNs / 1e9,
        r.mtimeNs === -1 ? old.mtimeMs / 1000 : r.mtime + r.mtimeNs / 1e9
      );
    }
    case "rename":
      return fs.renameSync(p, r.to);
    case "truncate":
      return fs.truncateSync(p, r.length);
    case "stat":
      return fs.statSync(p);
    case "lstat":
      return fs.lstatSync(p);
    case "link":
      return fs.linkSync(p, r.to);
    case "symlink":
      return fs.symlinkSync(p, r.to);
    case "readlink":
      return fs.readlinkSync(p);
    case "remove":
      return fs.lstatSync(p).isDirectory() ? fs.rmdirSync(p) : fs.unlinkSync(p);
    case "rm":
      return fs.rmSync(p, { recursive: r.recursive, force: r.force });
    case "readdir": {
      const entries = fs.readdirSync(p, { withFileTypes: true });
      return {
        names: entries.map((x) => x.name),
        kinds: entries.map((x) =>
          x.isDirectory()
            ? "directory"
            : x.isSymbolicLink()
              ? "link"
              : x.isFile()
                ? "file"
                : "other"
        )
      };
    }
    default:
      throw Error("Unknown file operation " + r.file);
  }
}

export function nodeFileRequest(request: unknown) {
  try {
    return { value: perform(request as Request) };
  } catch (e) {
    const err = e as NodeJS.ErrnoException;
    if (!err.code) {
      throw e;
    }
    return {
      error: { code: err.code, errno: err.errno, syscall: err.syscall, path: err.path }
    };
  }
}
