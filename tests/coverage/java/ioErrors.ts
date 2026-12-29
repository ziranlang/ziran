import type { Case } from "./cases.ts";

export const ioErrors: Case[] = [];
const string = "java.lang.String";
const io = "java.io.IOException";
const cause = `var cause=new ${io}("disk");`;
const error = 'var cause=new java.lang.Error("remote");';
const detail = '"request"';

function add(owner: string, member: string, setup: string, expression: string) {
  const api = owner + "." + member;
  ioErrors.push({
    id: "io-error-" + api,
    api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

function construct(
  owner: string,
  types: string,
  args: string,
  setup = cause,
  extra = ""
) {
  // RemoteException can include a newline. Preserve its location in one result row.
  add(
    owner,
    `${owner.split(".").at(-1)}(${types})`,
    setup + `var e=new ${owner}(${args});String text=e.toString();`,
    `text.replace('\\n','|')+"/"+(e.getCause()==cause)+"/"+(e.getCause()==null)` + extra
  );
}

function getters(owner: string, args: string, methods: string[], setup = cause) {
  for (const method of methods) {
    add(
      owner,
      method + "()",
      setup + `var e=new ${owner}(${args});`,
      method === "getCause" ? "e.getCause()==cause" : `e.${method}()`
    );
  }
}

const file = "java.nio.file.";
const triple = `${string},${string},${string}`;
const paths = '"a.log","b.log","denied"';
for (const name of [
  "FileSystemException",
  "AccessDeniedException",
  "AtomicMoveNotSupportedException",
  "DirectoryNotEmptyException",
  "FileAlreadyExistsException",
  "FileSystemLoopException",
  "NoSuchFileException",
  "NotDirectoryException",
  "NotLinkException"
]) {
  const owner = file + name;
  if (name !== "AtomicMoveNotSupportedException") {
    construct(owner, string, '"a.log"');
  }
  if (
    ![
      "DirectoryNotEmptyException",
      "FileSystemLoopException",
      "NotDirectoryException"
    ].includes(name)
  ) {
    construct(
      owner,
      triple,
      paths,
      cause +
        `boolean caught=false;try{throw new ${owner}("in","out","busy");}catch(java.nio.file.FileSystemException failure){caught=true;}`,
      '+"/"+caught'
    );
  }
}
const fsError = file + "FileSystemException";
getters(fsError, paths, ["getFile", "getOtherFile", "getReason"]);
add(
  fsError,
  "getMessage()",
  `var a=new ${fsError}(${paths});var b=new ${fsError}(null,"other",null);var c=new ${fsError}(null,null,"why");`,
  'a.getMessage()+"/"+b.getMessage()+"/"+c.getMessage()'
);
const user = file + "attribute.UserPrincipalNotFoundException";
construct(user, string, '"reader"', cause, '+"/"+e.getName()');
getters(user, '"operator"', ["getName"]);
for (const owner of [file + "InvalidPathException", "java.net.URISyntaxException"]) {
  const args = '"a b","space"';
  construct(owner, `${string},${string}`, args, cause, '+"/"+e.getIndex()');
  construct(
    owner,
    `${string},${string},int`,
    args + ",1",
    cause +
      `boolean rejected=false;try{new ${owner}(${args},-2);}catch(IllegalArgumentException bad){rejected=true;}`,
    '+"/"+rejected'
  );
  getters(owner, args + ",1", ["getInput", "getReason", "getIndex", "getMessage"]);
}
const retry = "java.net.HttpRetryException";
construct(
  retry,
  `${string},int`,
  '"retry",401',
  cause,
  '+"/"+e.getLocation()+"/"+e.responseCode()'
);
construct(
  retry,
  `${string},int,${string}`,
  '"redirect",307,"/next"',
  cause,
  '+"/"+e.getLocation()+"/"+e.responseCode()'
);
getters(retry, '"moved",302,"/after"', ["responseCode", "getLocation", "getReason"]);
const charset = "java.nio.charset.";
for (const name of ["IllegalCharsetNameException", "UnsupportedCharsetException"]) {
  construct(charset + name, string, '"bad@charset"');
  getters(charset + name, '"other"', ["getCharsetName"]);
}
for (const name of ["MalformedInputException", "UnmappableCharacterException"]) {
  construct(charset + name, "int", "3");
  getters(charset + name, "7", ["getMessage", "getInputLength"]);
}
construct(charset + "CoderMalfunctionError", "java.lang.Exception", "cause");
for (const owner of [
  file + "DirectoryIteratorException",
  "java.io.UncheckedIOException"
]) {
  construct(
    owner,
    io,
    "cause",
    cause +
      `boolean rejected=false;try{new ${owner}(null);}catch(NullPointerException n){rejected=true;}`,
    '+"/"+rejected'
  );
  getters(owner, "cause", ["getCause"]);
}
construct("java.io.UncheckedIOException", `${string},${io}`, detail + ",cause");
const interrupted = "java.io.InterruptedIOException";
for (const owner of [interrupted, "java.net.SocketTimeoutException"]) {
  construct(owner, "", "", cause, '+"/"+e.bytesTransferred');
  construct(owner, string, detail, cause, '+"/"+e.bytesTransferred');
}
add(
  interrupted,
  "bytesTransferred",
  `java.io.InterruptedIOException e=new ${interrupted}();int before=e.bytesTransferred;e.bytesTransferred=514;`,
  'before+"/"+e.bytesTransferred'
);
const invalid = "java.io.InvalidClassException";
for (const named of [false, true]) {
  for (const chained of [false, true]) {
    construct(
      invalid,
      (named ? string + "," : "") + string + (chained ? ",java.lang.Throwable" : ""),
      (named ? '"Writer",' : "") + detail + (chained ? ",cause" : ""),
      cause,
      '+"/"+e.classname'
    );
  }
}
add(
  invalid,
  "classname",
  `var e=new ${invalid}("why");e.classname="Reader";`,
  'e.classname+"/"+e.getMessage()'
);
add(
  invalid,
  "getMessage()",
  `var e=new ${invalid}("Writer","why");String before=e.getMessage();e.classname=null;`,
  'before+"/"+e.getMessage()'
);
const aborted = "java.io.WriteAbortedException";
construct(aborted, `${string},java.lang.Exception`, detail + ",cause");
const rmi = "java.rmi.";
const remote = rmi + "RemoteException";
const clone = rmi + "server.ServerCloneException";
for (const name of [
  "AccessException",
  "ConnectException",
  "ConnectIOException",
  "MarshalException",
  "NoSuchObjectException",
  "RemoteException",
  "ServerError",
  "ServerException",
  "ServerRuntimeException",
  "StubNotFoundException",
  "UnexpectedException",
  "UnknownHostException",
  "UnmarshalException",
  "server.ExportException",
  "server.ServerCloneException",
  "server.SkeletonMismatchException",
  "server.SkeletonNotFoundException",
  "server.SocketSecurityException"
]) {
  const owner = rmi + name;
  if (name === "RemoteException") {
    construct(owner, "", "");
  }
  if (name !== "ServerError" && name !== "ServerRuntimeException") {
    construct(owner, string, detail);
  }
  if (name === "NoSuchObjectException" || name === "server.SkeletonMismatchException") {
    continue;
  }
  const type =
    name === "ServerError"
      ? "Error"
      : name === "RemoteException"
        ? "Throwable"
        : "Exception";
  construct(
    owner,
    `${string},java.lang.${type}`,
    detail + ",cause",
    type === "Error" ? error : cause
  );
}
construct(rmi + "RMISecurityException", `${string},${string}`, '"denied","extra"');
for (const owner of [remote, clone, aborted]) {
  const setup = cause + `var e=new ${owner}("failed",cause);`;
  add(
    owner,
    "getCause()",
    setup + "boolean same=e.getCause()==cause;e.detail=null;",
    'same+"/"+(e.getCause()==null)'
  );
  add(
    owner,
    "getMessage()",
    setup + "String first=e.getMessage();e.detail=null;",
    `first.replace('\\n','|')+"/"+e.getMessage()`
  );
  add(
    owner,
    "detail",
    setup +
      'var other=new java.io.IOException("other");boolean initial=e.detail==cause;e.detail=other;',
    'initial+"/"+(e.getCause()==other)'
  );
}
const jmx = "javax.management.remote.JMXProviderException";
construct(jmx, "", "");
construct(jmx, string, detail);
construct(jmx, `${string},java.lang.Throwable`, detail + ",cause");
getters(jmx, detail + ",cause", ["getCause"]);
const server = "javax.management.remote.JMXServerErrorException";
construct(server, `${string},java.lang.Error`, detail + ",cause", error);
getters(server, detail + ",cause", ["getCause"], error);
