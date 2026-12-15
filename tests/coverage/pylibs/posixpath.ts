import {
  array,
  assign,
  expr,
  field,
  member,
  method,
  moduleCall,
  probe,
  step,
  variable,
  type Expr
} from "./expressions.ts";

const os = moduleCall("posixpath");
const path = (name: string) => moduleCall("pathlib")("Path", name);
const open = moduleCall("streams");
const op = (name: string, x: Expr, setup: Expr[] = []) =>
  probe("posixpath." + name, x, setup);

function equal(a: Expr, b: Expr) {
  return expr(
    `${a.py} == ${b.py}`,
    `${a.ts} === ${b.ts}`,
    `${a.lua} == ${b.lua}`,
    `zx_bool(zx_equal(${a.c}, ${b.c}))`
  );
}

const allow = member("posixpath", "ALLOW_MISSING");
const missing = os("realpath", "not-yet-created/missing", {
  ...allow,
  py: `strict=${allow.py}`
});
const source = "posix-report.txt";
const target = "posix-symlink";
const write = step(method(path(source), "write_text", "π hello"));
const left = variable("firstFile"),
  right = variable("secondFile");
const sameHandles = os("sameopenfile", method(left, "fileno"), method(right, "fileno"));
const stat = (name: string) => method(path(name), "stat");
export const posixpathCases = [
  ...[
    "sep",
    "altsep",
    "curdir",
    "pardir",
    "defpath",
    "devnull",
    "extsep",
    "pathsep",
    "supports_unicode_filenames"
  ].map((k) => op(k, member("posixpath", k))),
  op("ALLOW_MISSING", os("relpath", missing)),
  op(
    "join",
    array(os("join", "base", "leaf", ""), os("join", "discard", "/root", "bin"))
  ),
  op(
    "split",
    array(os("split", "//host"), os("split", "dir///name"), os("split", "/tmp/"))
  ),
  op("splitext", array(os("splitext", ".profile"), os("splitext", "dir/.a.tar.gz"))),
  op("splitdrive", os("splitdrive", "C:/root/path")),
  op(
    "splitroot",
    array(
      os("splitroot", "//host/share"),
      os("splitroot", "///foo"),
      os("splitroot", "local")
    )
  ),
  op("basename", os("basename", "/α/stats.csv")),
  op("dirname", array(os("dirname", "/dir///file"), os("dirname", "//host"))),
  op("isabs", array(os("isabs", "/tmp"), os("isabs", "./tmp"))),
  op("normcase", os("normcase", "./Hello/world.LOG")),
  op(
    "normpath",
    array(
      os("normpath", "a/b/../c/."),
      os("normpath", "//dir/./a"),
      os("normpath", "../..")
    )
  ),
  op(
    "commonpath",
    array(
      os("commonpath", array("/bin/hello", "/bin/help")),
      os("commonpath", array("a//b/./c", "a/b/e"))
    )
  ),
  op("commonprefix", os("commonprefix", array("/bin/hello", "/bin/help"))),
  op(
    "abspath",
    array(
      os("isabs", os("abspath", "docs")),
      os("relpath", os("abspath", "lib/../docs/readme"))
    )
  ),
  op(
    "relpath",
    array(os("relpath", "/app/docs/a", "/app/src/code"), os("relpath", "a/../b", "b"))
  ),
  op(
    "expanduser",
    array(
      os("isabs", os("expanduser", "~/docs")),
      os("relpath", os("expanduser", "~/docs"), os("expanduser", "~"))
    )
  ),
  op(
    "expandvars",
    array(
      os("expandvars", "${HOME}/notes/$ZX_UNSET_POSIX_TEST"),
      os("expandvars", "$HOME")
    )
  ),
  op("exists", array(os("exists", source), os("exists", "posix-absent")), [write]),
  op(
    "lexists",
    array(os("lexists", "posix-dangling"), os("exists", "posix-dangling")),
    [step(method(path("posix-dangling"), "symlink_to", "posix-absent"))]
  ),
  op("islink", array(os("islink", target), os("islink", source)), [
    write,
    step(method(path(target), "symlink_to", source))
  ]),
  op("realpath", os("relpath", os("realpath", "./posix-resolved")), [
    write,
    step(method(path("posix-resolved"), "symlink_to", source))
  ]),
  op("isfile", array(os("isfile", source), os("isfile", ".")), [write]),
  op("isdir", array(os("isdir", "."), os("isdir", source)), [write]),
  op("ismount", array(os("ismount", "/"), os("ismount", source)), [write]),
  op("isjunction", os("isjunction", ".")),
  op("isdevdrive", os("isdevdrive", "/")),
  op("getsize", os("getsize", source), [write]),
  // Independent stat queries avoid comparing clock values from different runs.
  ...["atime", "mtime", "ctime"].map((k) =>
    op("get" + k, equal(os("get" + k, source), field(stat(source), "st_" + k)), [write])
  ),
  op(
    "samefile",
    array(os("samefile", source, "posix-same"), os("samefile", source, ".")),
    [write, step(method(path("posix-same"), "hardlink_to", source))]
  ),
  op(
    "samestat",
    array(
      os("samestat", stat(source), stat("./" + source)),
      os("samestat", stat(source), stat("."))
    ),
    [write]
  ),
  op("sameopenfile", variable("sameResult"), [
    write,
    assign("firstFile", open("open", source, "r")),
    assign("secondFile", open("open", "./" + source, "r")),
    assign("sameResult", sameHandles),
    step(method(left, "close")),
    step(method(right, "close"))
  ])
];
