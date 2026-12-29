import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

// One receiver method per comparison. Constructors and observation helpers
// have no separate result unless exercised by a fixture of their own.
const reader = {
  Read: `p := make([]byte, 3)
 n, err := r.Read(p)
 fmt.Println(n, err == nil, string(p))
 m, e := r.Read(p)
 fmt.Println(m, e == nil, string(p[:m]))
 k, end := r.Read(p)
 fmt.Println(k, end.Error())`,
  ReadAt: `p := make([]byte, 3)
 n, err := r.ReadAt(p, 2)
 fmt.Println(n, string(p[:n]), err.Error(), r.Len())`,
  Seek: `i, err := r.Seek(-2, 2)
 fmt.Println(i, err == nil, r.Len())
 _, bad := r.Seek(-5, 1)
 fmt.Println(bad != nil, r.Len())`,
  Len: `fmt.Println(r.Len())
 r.Read(make([]byte, 2))
 fmt.Println(r.Len())`,
  Size: `r.Read(make([]byte, 2))
 fmt.Println(r.Size(), r.Len())`
};
const buffer = {
  WriteString: `n, err := r.WriteString("é!")
 fmt.Println(n, err == nil, r.String())`,
  Write: `n, err := r.Write([]byte("xy"))
 fmt.Println(n, err == nil, r.String())`,
  Read: `p := make([]byte, 5)
 n, err := r.Read(p)
 fmt.Println(n, err == nil, string(p[:n]), r.Len())`,
  Bytes: `r.Read(make([]byte, 1))
 p := r.Bytes()
 fmt.Println(len(p), string(p))
 p[0] = 'Z'
 fmt.Println(r.String())`,
  String: `fmt.Println(r.String())
 r.Read(make([]byte, 1))
 fmt.Println(r.String())`,
  Len: `fmt.Println(r.Len())
 r.Read(make([]byte, 1))
 fmt.Println(r.Len())`,
  Reset: `r.Read(make([]byte, 1))
 r.Reset()
 fmt.Println(r.Len())
 r.WriteString("new")
 fmt.Println(r.String())`
};

export function go(dir: string) {
  function run(...args: string[]) {
    return execFileSync("go", args, {
      encoding: "utf8",
      timeout: 60000,
      env: { ...process.env, GOTOOLCHAIN: "local", GOMAXPROCS: "2" }
    });
  }
  if (run("env", "GOVERSION").trim() !== "go1.27.4") {
    throw Error("Go 1.27.4 required");
  }
  function methods(type: string, init: string, cases: Record<string, string>) {
    const pkg = type.split(".")[0];
    return Object.entries(cases).map(([name, body]) => {
      const api = `${type}.${name}`;
      const input = `package main\nimport ("fmt"; "${pkg}")\nfunc main() {\n r := ${init}\n ${body}\n}\n`;
      const file = path.join(dir, `${api}.go`);
      fs.writeFileSync(file, input);
      return { api, input, expected: run("run", file) };
    });
  }
  return [
    ...methods("strings.Reader", 'strings.NewReader("abcd")', reader),
    ...methods("bytes.Buffer", 'bytes.NewBufferString("abc")', buffer)
  ];
}
