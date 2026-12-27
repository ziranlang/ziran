import {
  array,
  assign,
  expr,
  field,
  index,
  invoke,
  list,
  member,
  method,
  moduleCall,
  probe,
  step,
  variable,
  value,
  type Arg,
  type Expr
} from "./expressions.ts";

const lib = moduleCall("pathlib"),
  st = moduleCall("st");
const path = (...segments: string[]) => lib("Path", ...segments);
const posix = (x: Expr) => method(x, "as_posix");
const same = (a: Expr, b: Expr) =>
  expr(
    `${a.py} == ${b.py}`,
    `${a.ts} === ${b.ts}`,
    `${a.lua} == ${b.lua}`,
    `zx_bool(zx_equal(${a.c},${b.c}))`
  );
const classMethod = (type: "Path" | "PosixPath", name: string, ...args: Arg[]) =>
  invoke(
    {
      ...field(member("pathlib", type), name),
      lua: `operator.attrgetter("${name}")(pathlib.${type})`
    },
    ...args
  );
const home = classMethod("Path", "home"),
  cwd = classMethod("Path", "cwd");
const pcase = (k: string, x: Expr, setup: Expr[] = []) => probe("Path." + k, x, setup);

function keyword(name: string, flag: boolean) {
  const x = value(flag);
  return { ...x, py: `${name}=${x.py}` };
}

const win = lib("PureWindowsPath", "C:/Apps", "./Logs/log.txt"),
  unc = lib("PureWindowsPath", "//server/share/folder/notes");
const mode = (name: string) => field(method(path(name), "stat"), "st_mode");

function lexical(type: string) {
  const x = lib(type, "/data/./reports", "quarter 1.tar.gz");
  const f = (k: string, v: Expr) => probe(type + "." + k, v);
  return [
    ...["stem", "suffix", "suffixes", "drive", "root", "anchor", "parts"].map((k) =>
      f(k, field(x, k))
    ),
    f("as_posix", posix(x)),
    f("as_uri", method(x, "as_uri")),
    f(
      "is_absolute",
      array(method(x, "is_absolute"), method(lib(type, "local/name"), "is_absolute"))
    ),
    f(
      "is_relative_to",
      array(
        method(x, "is_relative_to", "/data"),
        method(x, "is_relative_to", "/da"),
        method(lib(type, "//data/reports"), "is_relative_to", "/")
      )
    ),
    f("is_reserved", method(lib(type, "CON.txt"), "is_reserved")),
    f(
      "parents",
      array(posix(index(field(x, "parents"), 0)), posix(index(field(x, "parents"), 2)))
    ),
    f("parser", method(field(x, "parser"), "join", "/a", "b", "c")),
    f("with_segments", posix(method(x, "with_segments", "other", "folder", "page"))),
    f("with_stem", posix(method(x, "with_stem", "invoice"))),
    f(
      "full_match",
      array(
        method(x, "full_match", "/data/**/*.gz"),
        method(x, "full_match", "/data/*.gz"),
        method(x, "full_match", "**/quarter [0-9].tar.gz"),
        method(x, "full_match", "**/*.GZ", keyword("case_sensitive", false))
      )
    )
  ];
}

function posixNames(type: "PurePosixPath" | "PurePath" | "PosixPath") {
  const pure = lib(type, "/srv/archive.tar.gz");
  return [
    ...["name", "parent"].map((k) =>
      probe(type + "." + k, k === "name" ? field(pure, k) : posix(field(pure, k)))
    ),
    ...["joinpath", "relative_to", "with_name", "with_suffix"].map((k, i) =>
      probe(
        type + "." + k,
        posix(method(pure, k, ["data", "/srv", "final.txt", ".xz"][i]))
      )
    ),
    probe(
      type + ".match",
      array(
        method(pure, "match", "*.tar.gz"),
        method(pure, "match", "*.txt"),
        method(pure, "match", "/*.gz"),
        method(pure, "match", "/srv/[a-c]*.gz")
      )
    )
  ];
}

function windowsNames() {
  const make = (...parts: string[]) => lib("PureWindowsPath", ...parts);
  const x = make("D:\\Documents", ".\\Sales", "April 1.tar.gz");
  const local = make("D:relative.txt");
  const rooted = make("\\logs");
  const f = (k: string, v: Expr) => probe("PureWindowsPath." + k, v);
  const parser = field(x, "parser"),
    ntpath = field(local, "ntpath");
  return [
    f(
      "parser",
      array(
        field(parser, "sep"),
        field(parser, "altsep"),
        method(parser, "join", "D:\\apps", "d:reports", "item.txt"),
        method(parser, "join", "D:\\apps", "\\logs", ""),
        method(parser, "join", "D:/apps", "E:other", "work"),
        method(parser, "join", "//host/share", "folder", "photo.png"),
        method(parser, "splitroot", "D:relative"),
        method(parser, "splitroot", "//server/share/path"),
        method(parser, "splitroot", "\\\\?\\UNC\\server\\root\\dir"),
        method(parser, "splitroot", "\\rooted")
      )
    ),
    f(
      "ntpath",
      array(
        method(ntpath, "normcase", "D:/Documents/MÜNCHEN"),
        method(ntpath, "splitdrive", "//server/share/path"),
        method(ntpath, "splitext", "D:\\docs.v2\\file.tar.gz"),
        method(ntpath, "splitext", "D:\\docs.v2\\.hidden"),
        method(ntpath, "normpath", x),
        method(ntpath, "split", "D:\\folder\\item"),
        method(ntpath, "basename", "c:page.txt"),
        method(ntpath, "dirname", "c:/parent//item"),
        method(ntpath, "normpath", "C:/one/../Two//./more"),
        method(ntpath, "normpath", "..\\A\\..\\.."),
        method(ntpath, "normpath", "//host/share/../../report"),
        method(ntpath, "isabs", "D:/folder"),
        method(ntpath, "isabs", "D:folder"),
        method(ntpath, "isabs", "\\folder"),
        method(ntpath, "isabs", "//server/share")
      )
    ),
    ...["name", "stem", "suffix", "suffixes"].map((k) => f(k, field(x, k))),
    ...["drive", "root", "anchor", "parts"].map((k) =>
      f(k, array(...[x, local, rooted, unc].map((p) => field(p, k))))
    ),
    f("as_posix", array(posix(x), posix(unc), posix(local))),
    f("as_uri", array(method(x, "as_uri"), method(unc, "as_uri"))),
    f(
      "is_absolute",
      array(...[x, local, rooted, unc].map((p) => method(p, "is_absolute")))
    ),
    f(
      "is_relative_to",
      array(
        method(x, "is_relative_to", "d:/documents"),
        method(x, "is_relative_to", "C:/Documents"),
        method(unc, "is_relative_to", "//SERVER/share")
      )
    ),
    f(
      "is_reserved",
      array(
        ...["LPT1.txt", "CoN", "notes.", "COM10.csv"].map((p) =>
          method(make(p), "is_reserved")
        )
      )
    ),
    f("parent", array(posix(field(x, "parent")), posix(field(local, "parent")))),
    f(
      "parents",
      array(
        posix(index(field(unc, "parents"), 1)),
        posix(index(field(x, "parents"), 2))
      )
    ),
    f(
      "joinpath",
      array(
        posix(method(x, "joinpath", "\\today")),
        posix(method(x, "joinpath", "E:/new"))
      )
    ),
    f("relative_to", posix(method(x, "relative_to", "d:/DOCUMENTS"))),
    f(
      "with_segments",
      posix(method(x, "with_segments", "//server/share", "logs", "archive"))
    ),
    f("with_stem", posix(method(x, "with_stem", "updated"))),
    f("with_name", posix(method(unc, "with_name", "update.md"))),
    f("with_suffix", posix(method(x, "with_suffix", ".xz"))),
    f(
      "match",
      array(
        method(x, "match", "sales/*.GZ"),
        method(x, "match", "sales/*.GZ", keyword("case_sensitive", true))
      )
    ),
    f(
      "full_match",
      array(
        method(x, "full_match", "d:/documents/**/*.GZ"),
        method(x, "full_match", "D:/Documents/*.gz"),
        method(x, "full_match", "**/April [0-9].tar.gz")
      )
    )
  ];
}

const write = (name: string, text = "text π") =>
  step(method(path(name), "write_text", text));
const sym = (link: string, target: string) =>
  step(method(path(link), "symlink_to", target));
const mkdir = (name: string) => step(method(path(name), "mkdir"));
const bytes = st("pack", "4B", 0, 255, 1, 98);
const file = variable("stream"),
  renamed = variable("renamed"),
  walk = variable("rows");
const metadataFile = "metadata.dat";

function failure(feature: string, fn: Expr, error: string, setup: Expr[] = []) {
  return probe(
    feature,
    expr("caught", "caught", "failure.kind", 'zx_get(zx_get(result,1),"kind")'),
    [
      ...setup,
      expr(
        `try:\n        ${fn.py}()\n    except ${error}:\n        caught = ${error}.__name__`,
        `let caught = ""; try { ${fn.ts}(); } catch (err: any) { caught = err.kind; }`,
        `local ok, failure = pcall(${fn.lua})`,
        `Value result=zxv_protect(${fn.c});`
      )
    ],
    feature.replaceAll(".", "-") + "-error"
  );
}

function move(op: string) {
  const source = "before-" + op,
    target = "after-" + op;
  return pcase(
    op,
    array(posix(renamed), method(renamed, "read_text"), method(path(source), "exists")),
    [
      write(source, "new contents"),
      ...(op === "replace" ? [write(target, "previous")] : []),
      assign("renamed", method(path(source), op, target))
    ]
  );
}

function files(op: string) {
  const root = "tree-" + op;
  const setup = [
    mkdir(root),
    mkdir(root + "/sub"),
    write(root + "/sub/result.csv"),
    write(root + "/top.txt")
  ];
  if (op === "walk") {
    return pcase(
      op,
      array(
        posix(index(index(walk, 0), 0)),
        index(index(walk, 0), 1),
        index(index(walk, 0), 2),
        posix(index(index(walk, 1), 0)),
        index(index(walk, 1), 2)
      ),
      [...setup, assign("rows", list(method(path(root), "walk")))]
    );
  }
  if (op === "iterdir") {
    return pcase(op, posix(index(list(method(path(root + "/sub"), op)), 0)), setup);
  }
  return pcase(
    op,
    posix(index(list(method(path(root), op, op === "glob" ? "*.txt" : "*.csv")), 0)),
    setup
  );
}

// Exercise the concrete constructor independently of Path. Use distinct files so
// a previous case cannot supply a successful lookup, link or directory entry.
function posixFiles() {
  const p = (name: string) => lib("PosixPath", name);
  const f = (name: string, observation: Expr, setup: Expr[] = []) =>
    probe("PosixPath." + name, observation, setup);
  const stat = (name: string, key: string) => field(method(p(name), "stat"), key);
  const put = (name: string, text = "abc") => step(method(p(name), "write_text", text));
  const dir = (name: string) => step(method(p(name), "mkdir"));
  const link = (name: string, target: string) =>
    step(method(p(name), "symlink_to", target));
  const here = classMethod("PosixPath", "cwd"),
    base = classMethod("PosixPath", "home");
  const relative = (x: Expr) => posix(method(x, "relative_to", here));
  return [
    f("cwd", array(method(here, "is_absolute"), method(here, "samefile", "."))),
    f("absolute", relative(method(p("p-dir/../p-file"), "absolute"))),
    f(
      "home",
      array(
        method(base, "is_absolute"),
        same(posix(base), posix(method(p("~"), "expanduser")))
      )
    ),
    f(
      "expanduser",
      posix(method(method(p("~/one/two"), "expanduser"), "relative_to", base))
    ),
    f("from_uri", posix(classMethod("PosixPath", "from_uri", "file:///opt/a%23b%20c"))),
    f("exists", array(method(p("p-real"), "exists"), method(p("p-gone"), "exists")), [
      put("p-real"),
      link("p-gone", "p-absent")
    ]),
    f(
      "mkdir",
      array(method(p("p-nested/a"), "is_dir"), method(p("p-nested"), "is_dir")),
      [step(method(p("p-nested/a"), "mkdir", 493, true))]
    ),
    ...["rmdir", "unlink"].map((k) => {
      const name = "p-" + k;
      return f(k, array(variable("before"), method(p(name), "exists")), [
        k === "rmdir" ? dir(name) : put(name),
        assign("before", method(p(name), "exists")),
        step(method(p(name), k))
      ]);
    }),
    f("touch", array(method(p("p-empty"), "is_file"), stat("p-empty", "st_size")), [
      step(method(p("p-empty"), "touch"))
    ]),
    f("open", array(variable("line"), field(file, "closed")), [
      put("p-open", "π\nnext"),
      assign("stream", method(p("p-open"), "open", "r")),
      assign("line", method(file, "readline")),
      step(method(file, "close"))
    ]),
    f("write_text", array(variable("count"), stat("p-text", "st_size")), [
      assign("count", method(p("p-text"), "write_text", "façade π"))
    ]),
    f("read_text", method(p("p-read"), "read_text"), [put("p-read", "one\ntwo π")]),
    f("write_bytes", array(variable("count"), stat("p-bytes", "st_size")), [
      assign("count", method(p("p-bytes"), "write_bytes", bytes))
    ]),
    f("read_bytes", list(st("unpack", "4B", method(p("p-binary"), "read_bytes"))), [
      step(method(p("p-binary"), "write_bytes", bytes))
    ]),
    f("stat", stat("p-meta", "st_size"), [put("p-meta", "résumé")]),
    ...["chmod", "lchmod"].map((k, i) => {
      const name = "p-" + k;
      return f(k, stat(name, "st_mode"), [
        put(name),
        step(method(p(name), k, i ? 420 : 384))
      ]);
    }),
    ...["owner", "group"].map((k) => {
      const name = "p-" + k;
      return f(k, same(method(p(name), k), method(p("."), k)), [put(name)]);
    }),
    f(
      "symlink_to",
      array(method(p("p-alias"), "is_symlink"), method(p("p-alias"), "read_text")),
      [put("p-dest"), link("p-alias", "p-dest")]
    ),
    f("readlink", posix(method(p("p-link"), "readlink")), [
      link("p-link", "../relative")
    ]),
    f(
      "lstat",
      array(
        field(method(p("p-pointer"), "lstat"), "st_size"),
        stat("p-pointer", "st_size")
      ),
      [put("p-target"), link("p-pointer", "p-target")]
    ),
    f("hardlink_to", array(variable("links"), method(p("p-hard"), "read_text")), [
      put("p-original"),
      step(method(p("p-hard"), "hardlink_to", "p-original")),
      assign("links", stat("p-original", "st_nlink")),
      step(method(p("p-original"), "unlink"))
    ]),
    f(
      "samefile",
      array(method(p("p-a"), "samefile", "p-b"), method(p("p-a"), "samefile", "p-c")),
      [put("p-a"), link("p-b", "p-a"), put("p-c")]
    ),
    f("resolve", relative(method(p("p-route/../p-end"), "resolve")), [
      dir("p-base"),
      dir("p-base/sub"),
      link("p-route", "p-base/sub")
    ]),
    ...[
      "is_dir",
      "is_file",
      "is_block_device",
      "is_char_device",
      "is_fifo",
      "is_junction",
      "is_socket",
      "is_symlink"
    ].map((k) => {
      const name = "p-" + k;
      return f(
        k,
        array(method(p(name), k), method(p("."), k), method(p(name + "-alias"), k)),
        [put(name), link(name + "-alias", name)]
      );
    }),
    f("is_mount", array(method(p("/"), "is_mount"), method(p("p-child"), "is_mount")), [
      dir("p-child")
    ]),
    ...["rename", "replace"].map((k) => {
      const src = "p-source-" + k,
        dst = "p-final-" + k;
      return f(
        k,
        array(posix(renamed), method(renamed, "read_text"), method(p(src), "exists")),
        [
          put(src, "new"),
          ...(k === "replace" ? [put(dst, "old")] : []),
          assign("renamed", method(p(src), k, dst))
        ]
      );
    }),
    ...["glob", "rglob", "iterdir", "walk"].map((k) => {
      const name = "p-tree-" + k,
        sub = name + "/folder";
      const setup = [
        dir(name),
        dir(sub),
        put(name + "/index.md"),
        put(sub + "/data.csv")
      ];
      if (k === "walk") {
        return f(
          k,
          array(
            index(index(walk, 0), 1),
            index(index(walk, 0), 2),
            posix(index(index(walk, 1), 0)),
            index(index(walk, 1), 2)
          ),
          [...setup, assign("rows", list(method(p(name), k)))]
        );
      }
      const entries =
        k === "iterdir"
          ? method(p(sub), k)
          : method(p(name), k, k === "glob" ? "*.md" : "*.csv");
      return f(k, posix(index(list(entries), 0)), setup);
    })
  ];
}

const unsupported = variable("unsupported");
const createUnsupported = assign(
  "unsupported",
  lib("UnsupportedOperation", "unavailable")
);

export const pathlibCases = [
  probe("PosixPath", posix(lib("PosixPath", "/var", "lib", "./db"))),
  probe(
    "PurePath",
    list(field(lib("PurePath", "docs", "../src", "./main.c"), "parts"))
  ),
  probe("PurePosixPath", posix(lib("PurePosixPath", "//host", "share", "./a"))),
  probe(
    "PureWindowsPath",
    array(
      field(win, "drive"),
      field(win, "root"),
      posix(win),
      field(unc, "drive"),
      field(unc, "parts"),
      field(field(field(unc, "parent"), "parent"), "drive"),
      field(method(win, "with_suffix", ".bak"), "drive"),
      posix(method(win, "relative_to", "c:/apps")),
      method(win, "match", "logs/*.TXT"),
      method(win, "match", "logs/*.TXT", keyword("case_sensitive", true)),
      method(lib("PureWindowsPath", "nul.txt"), "is_reserved")
    )
  ),
  probe(
    "UnsupportedOperation",
    index(field(lib("UnsupportedOperation", "not supported"), "args"), 0)
  ),
  failure(
    "WindowsPath",
    member("pathlib", "WindowsPath"),
    "pathlib.UnsupportedOperation"
  ),
  failure("Path.as_uri", field(path("relative.txt"), "as_uri"), "ValueError"),
  failure("Path.stat", field(path("no-such-file"), "stat"), "FileNotFoundError"),
  failure("Path.mkdir", field(path("occupied"), "mkdir"), "FileExistsError", [
    write("occupied")
  ]),
  failure("Path.unlink", field(path("keep-dir"), "unlink"), "IsADirectoryError", [
    mkdir("keep-dir")
  ]),
  ...lexical("Path"),
  ...lexical("PurePosixPath"),
  ...posixNames("PurePosixPath"),
  ...lexical("PurePath"),
  ...posixNames("PurePath"),
  ...lexical("PosixPath"),
  ...posixNames("PosixPath"),
  ...posixFiles(),
  ...windowsNames(),
  probe("UnsupportedOperation.add_note", field(unsupported, "__notes__"), [
    createUnsupported,
    step(method(unsupported, "add_note", "first")),
    step(method(unsupported, "add_note", "more context"))
  ]),
  probe(
    "UnsupportedOperation.with_traceback",
    same(method(unsupported, "with_traceback", null), unsupported),
    [createUnsupported]
  ),
  probe(
    "UnsupportedOperation.args",
    field(lib("UnsupportedOperation", "not available", 42), "args")
  ),
  probe(
    "Path.relative_to",
    posix(method(path("root/a/b"), "relative_to", "root/x", keyword("walk_up", true))),
    [],
    "relative-to-walk-up"
  ),
  pcase("cwd", array(method(cwd, "is_absolute"), method(cwd, "samefile", "."))),
  pcase(
    "absolute",
    posix(method(method(path("dir/../file"), "absolute"), "relative_to", cwd))
  ),
  pcase(
    "home",
    array(
      method(home, "is_absolute"),
      same(posix(home), posix(method(path("~"), "expanduser")))
    )
  ),
  pcase(
    "expanduser",
    posix(method(method(path("~/notes/a"), "expanduser"), "relative_to", home))
  ),
  pcase(
    "from_uri",
    posix(classMethod("Path", "from_uri", "file:///tmp/some%20file%23.txt"))
  ),
  pcase(
    "exists",
    array(method(path("existent"), "exists"), method(path("missing-file"), "exists")),
    [write("existent")]
  ),
  pcase(
    "mkdir",
    array(method(path("created/inner"), "is_dir"), method(path("created"), "is_dir")),
    [step(method(path("created/inner"), "mkdir", 493, true))]
  ),
  pcase("rmdir", array(variable("before"), method(path("remove-me"), "exists")), [
    mkdir("remove-me"),
    assign("before", method(path("remove-me"), "is_dir")),
    step(method(path("remove-me"), "rmdir"))
  ]),
  pcase(
    "touch",
    array(
      method(path("touched"), "is_file"),
      field(method(path("touched"), "stat"), "st_size")
    ),
    [step(method(path("touched"), "touch"))]
  ),
  pcase("unlink", array(variable("before"), method(path("delete-me"), "exists")), [
    write("delete-me"),
    assign("before", method(path("delete-me"), "is_file")),
    step(method(path("delete-me"), "unlink"))
  ]),
  pcase("open", array(variable("readBack"), field(file, "closed")), [
    write("open.txt", "line1\nline2"),
    assign("stream", method(path("open.txt"), "open", "r")),
    assign("readBack", method(file, "readline")),
    step(method(file, "close"))
  ]),
  probe(
    "Path.open",
    array(variable("readBack"), method(path("replaced.txt"), "read_text")),
    [
      write("replaced.txt", "old file"),
      write("incoming.txt", "replacement"),
      assign("stream", method(path("replaced.txt"), "open")),
      step(method(path("incoming.txt"), "replace", "replaced.txt")),
      assign("readBack", method(file, "read")),
      step(method(file, "close"))
    ],
    "open-across-replace"
  ),
  pcase(
    "write_text",
    array(variable("written"), field(method(path("chars"), "stat"), "st_size")),
    [assign("written", method(path("chars"), "write_text", "café π"))]
  ),
  pcase("read_text", method(path("read-text"), "read_text"), [
    write("read-text", "printable π")
  ]),
  pcase(
    "write_bytes",
    array(variable("written"), field(method(path("raw-data"), "stat"), "st_size")),
    [assign("written", method(path("raw-data"), "write_bytes", bytes))]
  ),
  pcase(
    "read_bytes",
    list(st("unpack", "4B", method(path("read-data"), "read_bytes"))),
    [step(method(path("read-data"), "write_bytes", bytes))]
  ),
  pcase("stat", field(method(path(metadataFile), "stat"), "st_size"), [
    write(metadataFile)
  ]),
  ...["chmod", "lchmod"].map((op, i) =>
    pcase(op, mode(op), [write(op), step(method(path(op), op, i ? 384 : 416))])
  ),
  ...["owner", "group"].map((k) =>
    pcase(
      k,
      array(
        same(method(path(k), k), method(path("."), k)),
        expr(
          "len(account) > 0",
          "account.length > 0",
          "#account > 0",
          "zx_bool(zx_length(account) > 0)"
        )
      ),
      [write(k), assign("account", method(path(k), k))]
    )
  ),
  pcase(
    "symlink_to",
    array(method(path("alias"), "read_text"), method(path("alias"), "is_symlink")),
    [write("real"), sym("alias", "real")]
  ),
  pcase("readlink", posix(method(path("raw-link"), "readlink")), [
    sym("raw-link", "../other/file")
  ]),
  pcase(
    "lstat",
    array(
      field(method(path("size-link"), "lstat"), "st_size"),
      field(method(path("size-link"), "stat"), "st_size")
    ),
    [write("link-destination", "abc"), sym("size-link", "link-destination")]
  ),
  pcase("hardlink_to", array(variable("links"), method(path("hard"), "read_text")), [
    write("origin"),
    step(method(path("hard"), "hardlink_to", "origin")),
    assign("links", field(method(path("origin"), "stat"), "st_nlink")),
    write("origin", "new value"),
    step(method(path("origin"), "unlink"))
  ]),
  pcase(
    "samefile",
    array(
      method(path("first"), "samefile", "second"),
      method(path("first"), "samefile", "third")
    ),
    [write("first"), write("third"), sym("second", "first")]
  ),
  pcase(
    "resolve",
    posix(method(method(path("redirect/a/../b"), "resolve"), "relative_to", cwd)),
    [mkdir("destination"), sym("redirect", "destination")]
  ),
  ...[
    "is_dir",
    "is_file",
    "is_block_device",
    "is_char_device",
    "is_fifo",
    "is_junction",
    "is_socket"
  ].map((k) => pcase(k, array(method(path(k), k), method(path("."), k)), [write(k)])),
  pcase(
    "is_symlink",
    array(method(path("dangling"), "is_symlink"), method(path("dangling"), "exists")),
    [sym("dangling", "missing")]
  ),
  pcase(
    "is_mount",
    array(method(path("/"), "is_mount"), method(path("mount-child"), "is_mount")),
    [mkdir("mount-child")]
  ),
  ...["rename", "replace"].map(move),
  ...["glob", "rglob", "iterdir", "walk"].map(files),
  probe(
    "Path.walk",
    array(
      posix(index(index(walk, 0), 0)),
      index(index(walk, 0), 2),
      index(index(walk, 1), 1)
    ),
    [
      mkdir("walk-alias"),
      mkdir("external-directory"),
      write("external-directory/target"),
      sym("walk-alias/link", "../external-directory"),
      assign("rows", list(method(path("walk-alias"), "walk", false, null, true)))
    ],
    "bottom-up-walk-following-links"
  ),
  probe(
    "Path.glob",
    array(
      posix(index(list(method(path("select"), "glob", "*/")), 0)),
      posix(
        index(
          list(
            method(path("select"), "glob", "*.TXT", keyword("case_sensitive", false))
          ),
          0
        )
      ),
      list(method(path("not-a-folder"), "glob", "*"))
    ),
    [mkdir("select"), write("select/readme.txt"), mkdir("select/documents")],
    "glob-directory-and-case-selection"
  )
];
