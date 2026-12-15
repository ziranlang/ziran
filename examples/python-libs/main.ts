import { print } from "ziran";
import * as shlex from "../../modules/python-shlex/shlex";
import * as re from "../../modules/python-re/re";
import * as pathlib from "../../modules/python-pathlib/pathlib";
import * as collections from "../../modules/python-collections/collections";
import * as datetime from "../../modules/python-datetime/datetime";
import * as struct from "../../modules/python-struct/struct";
import * as base64 from "../../modules/python-binascii/base64";
import * as random from "../../modules/python-random/random";
import * as statistics from "../../modules/python-statistics/statistics";
import * as urllibParse from "../../modules/python-urllib/urllib_parse";
import * as requests from "../../modules/requests/requests";
import * as np from "../../modules/numpy/numpy";
import * as itertools from "../../modules/python-itertools/itertools";
import * as functools from "../../modules/python-itertools/functools";
import * as argparse from "../../modules/python-argparse/argparse";
import * as tk from "../../modules/tkinter/tkinter";
import * as ttk from "../../modules/tkinter/tkinter_ttk";
import * as colorsys from "../../modules/python-colorsys/colorsys";
import * as fnmatch from "../../modules/python-pathlib/fnmatch";
import * as textwrap from "../../modules/python-string/textwrap";

export function main(): void {
  print("shlex: " + shlex.join(["echo", "a b"]));
  print("colorsys: " + JSON.stringify(colorsys.rgb_to_hsv(0.2, 0.4, 0.4)));
  print(
    "fnmatch: " + JSON.stringify(fnmatch.filter(["log.txt", "image.png"], "*.txt"))
  );
  print("textwrap: " + textwrap.fill("shared C99 text", 10));
  print("re: " + JSON.stringify(re.findall("\\d+", "port 8080 and 443")));

  const p = pathlib.Path("/var/log").joinpath("ziran", "server.log");
  print("pathlib: " + p.as_posix() + " " + p.stem + " " + p.suffix);

  const q = collections.deque([1, 2, 3], 3);
  q.append(4);
  const c = collections.Counter("ziran");
  print("collections: " + JSON.stringify(c.most_common(2)));

  const dt = datetime
    .datetime(2026, 12, 14, 12, 0, 0)
    .__add__(datetime.timedelta(0, 0, 0, 0, 0, 3));
  print("datetime: " + dt.isoformat());

  const blob = struct.pack(">HI", 7, 1024);
  const b64 = base64.b64encode(blob);
  print(
    "struct+base64: " + JSON.stringify(struct.unpack(">HI", base64.b64decode(b64)))
  );

  random.seed(42);
  print(
    "random+stats: " +
      String(statistics.mean([2, 4, 6, 8])) +
      " " +
      String(random.randint(1, 100))
  );

  const req = requests
    .Request("GET", "https://ziran-lang.org/api", {}, null, { q: "c99" })
    .prepare();
  print(
    "requests+url: " + req.url + " " + JSON.stringify(urllibParse.parse_qs("a=1&a=2").a)
  );

  const a = np.array([
    [1, 2],
    [3, 4]
  ]);
  const b = np.array([
    [2, 0],
    [1, 2]
  ]);
  print(
    "numpy: " +
      JSON.stringify(np.matmul(a, b).tolist()) +
      " det=" +
      String(np.linalg.det(a))
  );

  print(
    "itertools+functools: " +
      JSON.stringify(itertools.combinations([1, 2, 3], 2)) +
      " sum=" +
      String(functools.reduce((x: number, y: number) => x + y, [1, 2, 3, 4]))
  );

  const ap = argparse.ArgumentParser({ prog: "demo" });
  ap.add_argument("target");
  ap.add_argument("-n", "--count", { default: 1 });
  const ns = ap.parse_args(["build", "--count", "3"]);
  print("argparse: " + ns.target + " " + String(ns.count));

  const root = tk.Tk();
  root.title("Ziran Tk");
  const status = tk.StringVar(root, { value: "ready" });
  const btn = ttk.Button(root, { text: "Build" });
  btn.pack();
  const cv = tk.Canvas(root, { width: 160, height: 80 });
  const rect = cv.create_rectangle(10, 10, 90, 50, { fill: "teal" });
  root.update_idletasks();
  print(
    "tkinter: " +
      String(root.title()) +
      " " +
      String(status.get()) +
      " " +
      String(btn.cget("text")) +
      " " +
      String(cv.type(rect))
  );
  root.destroy();
}
