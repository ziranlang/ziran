import { numpyTypesCases } from "./numpy_types.ts";
import { numpySignalCases } from "./numpy_signal.ts";
import { numpyShapeCases } from "./numpy_shape.ts";
import { numpyReduceCases } from "./numpy_reduce.ts";
import { numpyPolyCases } from "./numpy_poly.ts";
import { numpyOrderCases } from "./numpy_order.ts";
import { numpyOptionsCases } from "./numpy_options.ts";
import { numpyNumericCases } from "./numpy_numeric.ts";
import { numpyMethodsCases } from "./numpy_methods.ts";
import { numpyMathCases } from "./numpy_math.ts";
import { numpyLinalgCases } from "./numpy_linalg.ts";
import { numpyJoinCases } from "./numpy_join.ts";
import { numpyIoCases } from "./numpy_io.ts";
import { numpyIndexCases } from "./numpy_index.ts";
import { numpyDatesCases } from "./numpy_dates.ts";
import { numpyNamespaceCases } from "./numpy_namespaces.ts";
import { randomCases } from "./random.ts";
import { collectionsCases } from "./collections.ts";
import { pathlibCases } from "./pathlib.ts";
import { posixpathCases } from "./posixpath.ts";
import { itertoolsCases } from "./itertools.ts";
import { datetimeCases } from "./datetime.ts";
import { argparseCases } from "./argparse.ts";
import { reCases } from "./re.ts";
import { urllibCases } from "./urllib.ts";
import { requestCases } from "./requests.ts";
import { structCases } from "./struct.ts";

export type Probe = {
  id: string;
  feature: string;
  pySetup?: string[];
  py: string;
  tsSetup?: string[];
  ts: string;
  luaSetup?: string[];
  lua: string;
  cSetup?: string[];
  c: string;
  tol?: number;
};

export type SuiteCases = {
  pyImports: string[];
  mods: Record<string, string>;
  probes: Probe[];
};

export const SUITE_CASES: Record<string, SuiteCases> = {
  re: {
    pyImports: ["import re"],
    mods: { re: "python-re/re.c" },
    probes: [
      ...reCases,
      {
        id: "compile",
        feature: "compile",
        py: "re.compile(r'[a-z]+').findall('a1 bb22 ccc')",
        ts: "re.compile('[a-z]+').findall('a1 bb22 ccc')",
        lua: "re.compile('[a-z]+').findall('a1 bb22 ccc')",
        c: 'zx_method(zx_call(re(compile), "[a-z]+"), "findall", "a1 bb22 ccc")'
      },
      {
        id: "search",
        feature: "search",
        py: "re.search(r'(\\w+)-(\\d+)', 'id: item-42!').groups()",
        ts: "re.search('(\\\\w+)-(\\\\d+)', 'id: item-42!').groups()",
        lua: "re.search('(\\\\w+)-(\\\\d+)', 'id: item-42!').groups()",
        c: 'zx_method(zx_call(re(search), "(\\\\w+)-(\\\\d+)", "id: item-42!"), "groups")'
      },
      {
        id: "match",
        feature: "match",
        py: "re.match(r'hello', 'HELLO world', re.IGNORECASE).group(0)",
        ts: "re.match('hello', 'HELLO world', re.IGNORECASE).group(0)",
        lua: "re.match('hello', 'HELLO world', re.IGNORECASE).group(0)",
        c: 'zx_method(zx_call(re(match), "hello", "HELLO world", 2), "group", 0)'
      },
      {
        id: "fullmatch",
        feature: "fullmatch",
        py: "[re.fullmatch(r'\\d{3}', '123') is not None, re.fullmatch(r'\\d{3}', '1234') is not None]",
        ts: "[re.fullmatch('\\\\d{3}', '123') !== null, re.fullmatch('\\\\d{3}', '1234') !== null]",
        lua: "table.array(re.fullmatch('\\\\d{3}', '123') ~= nil, re.fullmatch('\\\\d{3}', '1234') ~= nil)",
        c: 'zx_list(zx_bool(zx_truth(zx_call(re(fullmatch), "\\\\d{3}", "123"))), zx_bool(zx_truth(zx_call(re(fullmatch), "\\\\d{3}", "1234"))))'
      },
      {
        id: "findall",
        feature: "findall",
        py: "re.findall(r'\\d+', 'a1 b22 c333')",
        ts: "re.findall('\\\\d+', 'a1 b22 c333')",
        lua: "re.findall('\\\\d+', 'a1 b22 c333')",
        c: 'zx_call(re(findall), "\\\\d+", "a1 b22 c333")'
      },
      {
        id: "sub",
        feature: "sub",
        py: "re.sub(r'(\\w+)=(\\d+)', r'\\2:\\1', 'x=1 y=2')",
        ts: "re.sub('(\\\\w+)=(\\\\d+)', '\\\\2:\\\\1', 'x=1 y=2')",
        lua: "re.sub('(\\\\w+)=(\\\\d+)', '\\\\2:\\\\1', 'x=1 y=2')",
        c: 'zx_call(re(sub), "(\\\\w+)=(\\\\d+)", "\\\\2:\\\\1", "x=1 y=2")'
      },
      {
        id: "subn",
        feature: "subn",
        py: "re.subn(r'\\s+', '-', 'a  b   c')",
        ts: "re.subn('\\\\s+', '-', 'a  b   c')",
        lua: "re.subn('\\\\s+', '-', 'a  b   c')",
        c: 'zx_call(re(subn), "\\\\s+", "-", "a  b   c")'
      },
      {
        id: "split",
        feature: "split",
        py: "re.split(r'[,;\\s]+', 'a, b; c  d')",
        ts: "re.split('[,;\\\\s]+', 'a, b; c  d')",
        lua: "re.split('[,;\\\\s]+', 'a, b; c  d')",
        c: 'zx_call(re(split), "[,;\\\\s]+", "a, b; c  d")'
      },
      {
        id: "escape",
        feature: "escape",
        py: "re.escape('a.b+c?')",
        ts: "re.escape('a.b+c?')",
        lua: "re.escape('a.b+c?')",
        c: 'zx_call(re(escape), "a.b+c?")'
      },
      {
        id: "match-named",
        feature: "Match.group",
        pySetup: ["m = re.search(r'(?P<user>[a-z]+)@(?P<host>\\w+)', 'hi ada@ziran')"],
        py: "[m.group('user'), m.group('host'), list(m.span())]",
        tsSetup: [
          "const m = re.search('(?P<user>[a-z]+)@(?P<host>\\\\w+)', 'hi ada@ziran');"
        ],
        ts: "[m.group('user'), m.group('host'), m.span()]",
        luaSetup: [
          "local m = re.search('(?P<user>[a-z]+)@(?P<host>\\\\w+)', 'hi ada@ziran')"
        ],
        lua: "table.array(m.group('user'), m.group('host'), m.span())",
        cSetup: [
          'Value m = zx_call(re(search), "(?P<user>[a-z]+)@(?P<host>\\\\w+)", "hi ada@ziran");'
        ],
        c: 'zx_list(zx_method(m, "group", "user"), zx_method(m, "group", "host"), zx_method(m, "span"))'
      },
      {
        id: "match-span",
        feature: "Match.span",
        py: "re.search(r'\\d+', 'abc123def').span()",
        ts: "re.search('\\\\d+', 'abc123def').span()",
        lua: "re.search('\\\\d+', 'abc123def').span()",
        c: 'zx_method(zx_call(re(search), "\\\\d+", "abc123def"), "span")'
      },
      {
        id: "pattern-flags",
        feature: "Pattern.findall",
        py: "re.compile(r'^\\w+', re.MULTILINE).findall('one\\ntwo\\nthree')",
        ts: "re.compile('^\\\\w+', re.MULTILINE).findall('one\\ntwo\\nthree')",
        lua: "re.compile('^\\\\w+', re.MULTILINE).findall('one\\ntwo\\nthree')",
        c: 'zx_method(zx_call(re(compile), "^\\\\w+", 8), "findall", "one\\ntwo\\nthree")'
      }
    ]
  },

  pathlib: {
    pyImports: [
      "from pathlib import Path",
      "import pathlib, posixpath, operator, io, struct"
    ],
    mods: {
      pathlib: "python-pathlib/pathlib.c",
      posixpath: "python-pathlib/os_path.c",
      operator: "python-itertools/operator.c",
      streams: "python-io/io.c",
      st: "python-struct/struct.c"
    },
    probes: [
      ...posixpathCases,
      ...pathlibCases,
      {
        id: "path-ctor",
        feature: "Path",
        py: "str(Path('/var', 'log', 'app.log'))",
        ts: "pathlib.Path('/var', 'log', 'app.log').as_posix()",
        lua: "pathlib.Path('/var', 'log', 'app.log').as_posix()",
        c: 'zx_method(zx_call(pathlib(Path), "/var", "log", "app.log"), "as_posix")'
      },
      {
        id: "joinpath",
        feature: "Path.joinpath",
        py: "str(Path('/srv') / 'ziran' / 'main.c')",
        ts: "pathlib.Path('/srv').joinpath('ziran', 'main.c').as_posix()",
        lua: "pathlib.Path('/srv').joinpath('ziran', 'main.c').as_posix()",
        c: 'zx_method(zx_method(zx_call(pathlib(Path), "/srv"), "joinpath", "ziran", "main.c"), "as_posix")'
      },
      {
        id: "name-stem-suffix",
        feature: "Path.name",
        pySetup: ["p = Path('/tmp/archive.tar.gz')"],
        py: "[p.name, p.stem, p.suffix, p.suffixes]",
        tsSetup: ["const p = pathlib.Path('/tmp/archive.tar.gz');"],
        ts: "[p.name, p.stem, p.suffix, p.suffixes]",
        luaSetup: ["local p = pathlib.Path('/tmp/archive.tar.gz')"],
        lua: "table.array(p.name, p.stem, p.suffix, p.suffixes)",
        cSetup: ['Value p = zx_call(pathlib(Path), "/tmp/archive.tar.gz");'],
        c: 'zx_list(zx_get(p, "name"), zx_get(p, "stem"), zx_get(p, "suffix"), zx_get(p, "suffixes"))'
      },
      {
        id: "parts-parent",
        feature: "Path.parent",
        pySetup: ["p = Path('/a/b/c.txt')"],
        py: "[list(p.parts), str(p.parent), p.is_absolute()]",
        tsSetup: ["const p = pathlib.Path('/a/b/c.txt');"],
        ts: "[p.parts, p.parent.as_posix(), p.is_absolute()]",
        luaSetup: ["local p = pathlib.Path('/a/b/c.txt')"],
        lua: "table.array(p.parts, p.parent.as_posix(), p.is_absolute())",
        cSetup: ['Value p = zx_call(pathlib(Path), "/a/b/c.txt");'],
        c: 'zx_list(zx_get(p, "parts"), zx_method(zx_get(p, "parent"), "as_posix"), zx_method(p, "is_absolute"))'
      },
      {
        id: "with-name",
        feature: "Path.with_name",
        py: "str(Path('/a/b.txt').with_name('c.md'))",
        ts: "pathlib.Path('/a/b.txt').with_name('c.md').as_posix()",
        lua: "pathlib.Path('/a/b.txt').with_name('c.md').as_posix()",
        c: 'zx_method(zx_method(zx_call(pathlib(Path), "/a/b.txt"), "with_name", "c.md"), "as_posix")'
      },
      {
        id: "with-suffix",
        feature: "Path.with_suffix",
        py: "str(Path('/a/b.txt').with_suffix('.json'))",
        ts: "pathlib.Path('/a/b.txt').with_suffix('.json').as_posix()",
        lua: "pathlib.Path('/a/b.txt').with_suffix('.json').as_posix()",
        c: 'zx_method(zx_method(zx_call(pathlib(Path), "/a/b.txt"), "with_suffix", ".json"), "as_posix")'
      },
      {
        id: "relative-to",
        feature: "Path.relative_to",
        py: "[str(Path('/a/b/c').relative_to('/a')), Path('/a/b/c').is_relative_to('/a/b')]",
        ts: "[pathlib.Path('/a/b/c').relative_to('/a').as_posix(), pathlib.Path('/a/b/c').is_relative_to('/a/b')]",
        lua: "table.array(pathlib.Path('/a/b/c').relative_to('/a').as_posix(), pathlib.Path('/a/b/c').is_relative_to('/a/b'))",
        c: 'zx_list(zx_method(zx_method(zx_call(pathlib(Path), "/a/b/c"), "relative_to", "/a"), "as_posix"), zx_method(zx_call(pathlib(Path), "/a/b/c"), "is_relative_to", "/a/b"))'
      },
      {
        id: "match",
        feature: "Path.match",
        py: "[Path('a/b/main.py').match('*.py'), Path('a/b/main.py').match('b/*.c')]",
        ts: "[pathlib.Path('a/b/main.py').match('*.py'), pathlib.Path('a/b/main.py').match('b/*.c')]",
        lua: "table.array(pathlib.Path('a/b/main.py').match('*.py'), pathlib.Path('a/b/main.py').match('b/*.c'))",
        c: 'zx_list(zx_method(zx_call(pathlib(Path), "a/b/main.py"), "match", "*.py"), zx_method(zx_call(pathlib(Path), "a/b/main.py"), "match", "b/*.c"))'
      },
      {
        id: "posix-join",
        feature: "posixpath.join",
        py: "[posixpath.join('a', 'b', 'c'), posixpath.basename('/x/y.c'), posixpath.dirname('/x/y.c')]",
        ts: "[posixpath.join('a', 'b', 'c'), posixpath.basename('/x/y.c'), posixpath.dirname('/x/y.c')]",
        lua: "table.array(posixpath.join('a', 'b', 'c'), posixpath.basename('/x/y.c'), posixpath.dirname('/x/y.c'))",
        c: 'zx_list(zx_call(posixpath(join), "a", "b", "c"), zx_call(posixpath(basename), "/x/y.c"), zx_call(posixpath(dirname), "/x/y.c"))'
      },
      {
        id: "posix-splitext",
        feature: "posixpath.splitext",
        py: "[posixpath.splitext('a/b.ts'), posixpath.normpath('a/b/../c/./d')]",
        ts: "[posixpath.splitext('a/b.ts'), posixpath.normpath('a/b/../c/./d')]",
        lua: "table.array(posixpath.splitext('a/b.ts'), posixpath.normpath('a/b/../c/./d'))",
        c: 'zx_list(zx_call(posixpath(splitext), "a/b.ts"), zx_call(posixpath(normpath), "a/b/../c/./d"))'
      }
    ]
  },

  collections: {
    pyImports: [
      "from collections import deque, Counter, defaultdict, OrderedDict, namedtuple",
      "import collections, heapq, bisect, operator, itertools, functools"
    ],
    mods: {
      col: "python-collections/collections.c",
      operator: "python-itertools/operator.c",
      it: "python-itertools/itertools.c",
      fn: "python-itertools/functools.c",
      heapq: "python-collections/heapq.c",
      bisect: "python-collections/bisect.c"
    },
    probes: [
      ...collectionsCases,
      {
        id: "deque",
        feature: "deque",
        pySetup: ["d = deque([1, 2, 3], maxlen=3)", "d.append(4)", "d.appendleft(0)"],
        py: "list(d)",
        tsSetup: [
          "const d = col.deque([1, 2, 3], 3);",
          "d.append(4);",
          "d.appendleft(0);"
        ],
        ts: "[d.__getitem__(0), d.__getitem__(1), d.__getitem__(2)]",
        luaSetup: [
          "local d = col.deque(table.array(1, 2, 3), 3)",
          "d.append(4)",
          "d.appendleft(0)"
        ],
        lua: "table.array(d.__getitem__(0), d.__getitem__(1), d.__getitem__(2))",
        cSetup: [
          "Value d = zx_call(col(deque), zx_list(1, 2, 3), 3);",
          'zx_method(d, "append", 4);',
          'zx_method(d, "appendleft", 0);'
        ],
        c: 'zx_list(zx_method(d, "__getitem__", 0), zx_method(d, "__getitem__", 1), zx_method(d, "__getitem__", 2))'
      },
      {
        id: "deque-rotate",
        feature: "deque.rotate",
        pySetup: ["d = deque([1, 2, 3, 4])", "d.rotate(1)"],
        py: "[d.pop(), d.popleft()]",
        tsSetup: ["const d = col.deque([1, 2, 3, 4]);", "d.rotate(1);"],
        ts: "[d.pop(), d.popleft()]",
        luaSetup: ["local d = col.deque(table.array(1, 2, 3, 4))", "d.rotate(1)"],
        lua: "table.array(d.pop(), d.popleft())",
        cSetup: [
          "Value d = zx_call(col(deque), zx_list(1, 2, 3, 4));",
          'zx_method(d, "rotate", 1);'
        ],
        c: 'zx_list(zx_method(d, "pop"), zx_method(d, "popleft"))'
      },
      {
        id: "counter",
        feature: "Counter",
        pySetup: ["c = Counter('abracadabra')"],
        py: "[c.most_common(2), c.total()]",
        tsSetup: ["const c = col.Counter('abracadabra');"],
        ts: "[c.most_common(2), c.total()]",
        luaSetup: ["local c = col.Counter('abracadabra')"],
        lua: "table.array(c.most_common(2), c.total())",
        cSetup: ['Value c = zx_call(col(Counter), "abracadabra");'],
        c: 'zx_list(zx_method(c, "most_common", 2), zx_method(c, "total"))'
      },
      {
        id: "ordered-dict",
        feature: "OrderedDict",
        pySetup: [
          "od = OrderedDict([('a', 1), ('b', 2), ('c', 3)])",
          "od.move_to_end('a')"
        ],
        py: "[list(od.keys()), od.popitem(last=False)]",
        tsSetup: [
          "const od = col.OrderedDict([['a', 1], ['b', 2], ['c', 3]]);",
          "od.move_to_end('a');"
        ],
        ts: "[od.keys(), od.popitem(false)]",
        luaSetup: [
          "local od = col.OrderedDict(table.array(table.array('a', 1), table.array('b', 2), table.array('c', 3)))",
          "od.move_to_end('a')"
        ],
        lua: "table.array(od.keys(), od.popitem(false))",
        cSetup: [
          'Value od = zx_call(col(OrderedDict), zx_list(zx_list("a", 1), zx_list("b", 2), zx_list("c", 3)));',
          'zx_method(od, "move_to_end", "a");'
        ],
        c: 'zx_list(zx_method(od, "keys"), zx_method(od, "popitem", zx_bool(0)))'
      },
      {
        id: "namedtuple",
        feature: "namedtuple",
        pySetup: ["Pt = namedtuple('Pt', 'x y')", "p = Pt(3, 4)"],
        py: "[p.x, p.y, p[0]]",
        tsSetup: ["const Pt = col.namedtuple('Pt', 'x y');", "const p = Pt(3, 4);"],
        ts: "[p.x, p.y, p.__getitem__(0)]",
        luaSetup: ["local Pt = col.namedtuple('Pt', 'x y')", "local p = Pt(3, 4)"],
        lua: "table.array(p.x, p.y, p.__getitem__(0))",
        cSetup: [
          'Value Pt = zx_call(col(namedtuple), "Pt", "x y");',
          "Value p = zx_call(Pt, 3, 4);"
        ],
        c: 'zx_list(zx_get(p, "x"), zx_get(p, "y"), zx_method(p, "__getitem__", 0))'
      },
      {
        id: "heapq",
        feature: "heapq.heapify",
        pySetup: ["h = [5, 1, 8, 3]", "heapq.heapify(h)", "heapq.heappush(h, 0)"],
        py: "[heapq.heappop(h), heapq.heappop(h), heapq.nlargest(2, [9, 2, 7, 4])]",
        tsSetup: [
          "const h = [5, 1, 8, 3];",
          "heapq.heapify(h);",
          "heapq.heappush(h, 0);"
        ],
        ts: "[heapq.heappop(h), heapq.heappop(h), heapq.nlargest(2, [9, 2, 7, 4])]",
        luaSetup: [
          "local h = table.array(5, 1, 8, 3)",
          "heapq.heapify(h)",
          "heapq.heappush(h, 0)"
        ],
        lua: "table.array(heapq.heappop(h), heapq.heappop(h), heapq.nlargest(2, table.array(9, 2, 7, 4)))",
        cSetup: [
          "Value h = zx_list(5, 1, 8, 3);",
          "zx_call(heapq(heapify), h);",
          "zx_call(heapq(heappush), h, 0);"
        ],
        c: "zx_list(zx_call(heapq(heappop), h), zx_call(heapq(heappop), h), zx_call(heapq(nlargest), 2, zx_list(9, 2, 7, 4)))"
      },
      {
        id: "bisect",
        feature: "bisect.bisect_left",
        pySetup: ["xs = [10, 20, 20, 30]", "bisect.insort(xs, 25)"],
        py: "[bisect.bisect_left(xs, 20), bisect.bisect_right(xs, 20), xs]",
        tsSetup: ["const xs = [10, 20, 20, 30];", "bisect.insort(xs, 25);"],
        ts: "[bisect.bisect_left(xs, 20), bisect.bisect_right(xs, 20), xs]",
        luaSetup: ["local xs = table.array(10, 20, 20, 30)", "bisect.insort(xs, 25)"],
        lua: "table.array(bisect.bisect_left(xs, 20), bisect.bisect_right(xs, 20), xs)",
        cSetup: [
          "Value xs = zx_list(10, 20, 20, 30);",
          "zx_call(bisect(insort), xs, 25);"
        ],
        c: "zx_list(zx_call(bisect(bisect_left), xs, 20), zx_call(bisect(bisect_right), xs, 20), xs)"
      }
    ]
  },

  datetime: {
    pyImports: ["import datetime"],
    mods: {
      dt: "python-datetime/datetime.c",
      op: "python-itertools/operator.c",
      fn: "python-itertools/functools.c"
    },
    probes: [
      ...datetimeCases,
      {
        id: "date-iso",
        feature: "date",
        pySetup: ["d = datetime.date(2026, 12, 14)"],
        py: "[d.isoformat(), d.weekday(), d.isoweekday(), d.toordinal(), list(d.isocalendar())]",
        tsSetup: ["const d = dt.date(2026, 12, 14);"],
        ts: "[d.isoformat(), d.weekday(), d.isoweekday(), d.toordinal(), d.isocalendar()]",
        luaSetup: ["local d = dt.date(2026, 12, 14)"],
        lua: "table.array(d.isoformat(), d.weekday(), d.isoweekday(), d.toordinal(), d.isocalendar())",
        cSetup: ["Value d = zx_call(dt(date), 2026, 12, 14);"],
        c: 'zx_list(zx_method(d, "isoformat"), zx_method(d, "weekday"), zx_method(d, "isoweekday"), zx_method(d, "toordinal"), zx_method(d, "isocalendar"))'
      },
      {
        id: "timedelta",
        feature: "timedelta",
        pySetup: [
          "a = datetime.datetime(2026, 12, 14, 22, 30, 0)",
          "b = a + datetime.timedelta(days=1, hours=3, minutes=45)"
        ],
        py: "[b.isoformat(), (b - a).total_seconds()]",
        tsSetup: [
          "const a = dt.datetime(2026, 12, 14, 22, 30, 0);",
          "const td = dt.timedelta(1, 0, 0, 0, 45, 3);",
          "const b = a.__add__(td);"
        ],
        ts: "[b.isoformat(), b.__sub__(a).total_seconds()]",
        luaSetup: [
          "local a = dt.datetime(2026, 12, 14, 22, 30, 0)",
          "local td = dt.timedelta(1, 0, 0, 0, 45, 3)",
          "local b = a.__add__(td)"
        ],
        lua: "table.array(b.isoformat(), b.__sub__(a).total_seconds())",
        cSetup: [
          "Value a = zx_call(dt(datetime), 2026, 12, 14, 22, 30, 0);",
          "Value td = zx_call(dt(timedelta), 1, 0, 0, 0, 45, 3);",
          'Value b = zx_method(a, "__add__", td);'
        ],
        c: 'zx_list(zx_method(b, "isoformat"), zx_method(zx_method(b, "__sub__", a), "total_seconds"))'
      },
      {
        id: "fromisoformat",
        feature: "datetime.fromisoformat",
        pySetup: ["x = datetime.datetime.fromisoformat('2026-03-01T08:15:30')"],
        py: "[x.strftime('%Y/%m/%d %H:%M'), x.replace(year=2027).isoformat()]",
        tsSetup: ["const x = dt.datetime.fromisoformat('2026-03-01T08:15:30');"],
        ts: "[x.strftime('%Y/%m/%d %H:%M'), x.replace(2027).isoformat()]",
        luaSetup: ["local x = dt.datetime_fromisoformat('2026-03-01T08:15:30')"],
        lua: "table.array(x.strftime('%Y/%m/%d %H:%M'), x.replace(2027).isoformat())",
        cSetup: [
          'Value x = zx_call(zx_get(dt(datetime), "fromisoformat"), "2026-03-01T08:15:30");'
        ],
        c: 'zx_list(zx_method(x, "strftime", "%Y/%m/%d %H:%M"), zx_method(zx_method(x, "replace", 2027), "isoformat"))'
      },
      {
        id: "strptime",
        feature: "datetime.strptime",
        py: "datetime.datetime.strptime('14/12/2026 09:05', '%d/%m/%Y %H:%M').isoformat()",
        ts: "dt.datetime.strptime('14/12/2026 09:05', '%d/%m/%Y %H:%M').isoformat()",
        lua: "dt.datetime_strptime('14/12/2026 09:05', '%d/%m/%Y %H:%M').isoformat()",
        c: 'zx_method(zx_call(zx_get(dt(datetime), "strptime"), "14/12/2026 09:05", "%d/%m/%Y %H:%M"), "isoformat")'
      },
      {
        id: "timezone",
        feature: "timezone",
        pySetup: ["x = datetime.datetime(2026, 1, 1, 0, 0, 0, tzinfo=datetime.UTC)"],
        py: "[x.isoformat(), x.timestamp()]",
        tsSetup: ["const x = dt.datetime(2026, 1, 1, 0, 0, 0, 0, dt.UTC);"],
        ts: "[x.isoformat(), x.timestamp()]",
        luaSetup: ["local x = dt.datetime(2026, 1, 1, 0, 0, 0, 0, dt.UTC)"],
        lua: "table.array(x.isoformat(), x.timestamp())",
        cSetup: ["Value x = zx_call(dt(datetime), 2026, 1, 1, 0, 0, 0, 0, dt(UTC));"],
        c: 'zx_list(zx_method(x, "isoformat"), zx_method(x, "timestamp"))'
      }
    ]
  },

  struct: {
    pyImports: ["import struct, base64, io"],
    mods: {
      st: "python-struct/struct.c",
      b64: "python-binascii/base64.c",
      streams: "python-io/io.c"
    },
    probes: [
      ...structCases,
      {
        id: "calcsize",
        feature: "calcsize",
        py: "[struct.calcsize('>HI'), struct.calcsize('<2bqd')]",
        ts: "[st.calcsize('>HI'), st.calcsize('<2bqd')]",
        lua: "table.array(st.calcsize('>HI'), st.calcsize('<2bqd'))",
        c: 'zx_list(zx_call(st(calcsize), ">HI"), zx_call(st(calcsize), "<2bqd"))'
      },
      {
        id: "pack-unpack",
        feature: "pack",
        pySetup: ["buf = struct.pack('>HIh', 7, 1024, -12)"],
        py: "[list(buf), list(struct.unpack('>HIh', buf))]",
        tsSetup: ["const buf = st.pack('>HIh', 7, 1024, -12);"],
        ts: "[Array.from(buf), st.unpack('>HIh', buf)]",
        luaSetup: ["local buf = st.pack('>HIh', 7, 1024, -12)"],
        lua: "table.array(st.unpack('8B', buf), st.unpack('>HIh', buf))",
        cSetup: ['Value buf = zx_call(st(pack), ">HIh", 7, 1024, -12);'],
        c: 'zx_list(zx_call(st(unpack), "8B", buf), zx_call(st(unpack), ">HIh", buf))'
      },
      {
        id: "unpack-float",
        feature: "unpack",
        py: "[list(struct.unpack('<efd', struct.pack('<efd', 1.5, -3.25, 0.125))), list(struct.pack('>2e', -2, 65504))]",
        ts: "[st.unpack('<efd', st.pack('<efd', 1.5, -3.25, 0.125)), Array.from(st.pack('>2e', -2, 65504))]",
        lua: "table.array(st.unpack('<efd', st.pack('<efd', 1.5, -3.25, 0.125)), st.unpack('4B', st.pack('>2e', -2, 65504)))",
        c: 'zx_list(zx_call(st(unpack), "<efd", zx_call(st(pack), "<efd", 1.5, -3.25, 0.125)), zx_call(st(unpack), "4B", zx_call(st(pack), ">2e", -2, 65504)))',
        tol: 1e-6
      },
      {
        id: "struct-obj",
        feature: "Struct",
        pySetup: ["s = struct.Struct('>2H')"],
        py: "[s.size, s.unpack(s.pack(10, 20))]",
        tsSetup: ["const s = st.Struct('>2H');"],
        ts: "[s.size, s.unpack(s.pack(10, 20))]",
        luaSetup: ["local s = st.Struct('>2H')"],
        lua: "table.array(s.size, s.unpack(s.pack(10, 20)))",
        cSetup: ['Value s = zx_call(st(Struct), ">2H");'],
        c: 'zx_list(zx_get(s, "size"), zx_method(s, "unpack", zx_method(s, "pack", 10, 20)))'
      },
      {
        id: "b64",
        feature: "base64.b64encode",
        py: "[list(base64.b64encode(b'hello!')), list(base64.b64decode(b'aGVsbG8h'))]",
        ts: "[Array.from(b64.b64encode(new Uint8Array([104,101,108,108,111,33]))), Array.from(b64.b64decode('aGVsbG8h'))]",
        lua: "table.array(st.unpack('8B', b64.b64encode(st.pack('6B', 104,101,108,108,111,33))), st.unpack('6B', b64.b64decode('aGVsbG8h')))",
        c: 'zx_list(zx_call(st(unpack), "8B", zx_call(b64(b64encode), zx_call(st(pack), "6B", 104,101,108,108,111,33))), zx_call(st(unpack), "6B", zx_call(b64(b64decode), "aGVsbG8h")))'
      },
      {
        id: "urlsafe-b64",
        feature: "base64.urlsafe_b64encode",
        py: "list(base64.urlsafe_b64encode(bytes([251, 255, 191])))",
        ts: "Array.from(b64.urlsafe_b64encode(new Uint8Array([251, 255, 191])))",
        lua: "st.unpack('4B', b64.urlsafe_b64encode(st.pack('3B', 251, 255, 191)))",
        c: 'zx_call(st(unpack), "4B", zx_call(b64(urlsafe_b64encode), zx_call(st(pack), "3B", 251, 255, 191)))'
      },
      {
        id: "b16",
        feature: "base64.b16encode",
        py: "[list(base64.b16encode(b'AZ')), list(base64.b16decode('415A'))]",
        ts: "[Array.from(b64.b16encode(new Uint8Array([65, 90]))), Array.from(b64.b16decode('415A'))]",
        lua: "table.array(st.unpack('4B', b64.b16encode(st.pack('2B', 65, 90))), st.unpack('2B', b64.b16decode('415A')))",
        c: 'zx_list(zx_call(st(unpack), "4B", zx_call(b64(b16encode), zx_call(st(pack), "2B", 65, 90))), zx_call(st(unpack), "2B", zx_call(b64(b16decode), "415A")))'
      }
    ]
  },

  random: {
    pyImports: ["import random, statistics, struct"],
    mods: {
      rnd: "python-random/random.c",
      stat: "python-statistics/statistics.c",
      st: "python-struct/struct.c",
      fn: "python-itertools/functools.c"
    },
    probes: [
      ...randomCases,
      {
        id: "seed-repeat",
        feature: "seed",
        pySetup: [
          "random.seed(123)",
          "a = random.randint(1, 1000)",
          "random.seed(123)",
          "b = random.randint(1, 1000)"
        ],
        py: "a == b and 1 <= a <= 1000",
        tsSetup: [
          "rnd.seed(123);",
          "const a = rnd.randint(1, 1000);",
          "rnd.seed(123);",
          "const b = rnd.randint(1, 1000);"
        ],
        ts: "a === b && a >= 1 && a <= 1000",
        luaSetup: [
          "rnd.seed(123)",
          "local a = rnd.randint(1, 1000)",
          "rnd.seed(123)",
          "local b = rnd.randint(1, 1000)"
        ],
        lua: "a == b and a >= 1 and a <= 1000",
        cSetup: [
          "zx_call(rnd(seed), 123);",
          "double a = zx_number(zx_call(rnd(randint), 1, 1000));",
          "zx_call(rnd(seed), 123);",
          "double b = zx_number(zx_call(rnd(randint), 1, 1000));"
        ],
        c: "zx_bool(a == b && a >= 1 && a <= 1000)"
      },
      {
        id: "sample",
        feature: "sample",
        pySetup: ["random.seed(9)", "s = random.sample([10, 20, 30, 40, 50], 3)"],
        py: "[len(s), len(set(s)) == 3]",
        tsSetup: ["rnd.seed(9);", "const s = rnd.sample([10, 20, 30, 40, 50], 3);"],
        ts: "[s.length, new Set(s).size === 3]",
        luaSetup: [
          "rnd.seed(9)",
          "local s = rnd.sample(table.array(10, 20, 30, 40, 50), 3)"
        ],
        lua: "table.array(#s, s[1] ~= s[2] and s[2] ~= s[3] and s[1] ~= s[3])",
        cSetup: [
          "zx_call(rnd(seed), 9);",
          "Value s = zx_call(rnd(sample), zx_list(10, 20, 30, 40, 50), 3);"
        ],
        c: "zx_list(zx_length(s), zx_bool(!zx_equal(zx_get(s, 0), zx_get(s, 1)) && !zx_equal(zx_get(s, 1), zx_get(s, 2))))"
      },
      {
        id: "mean-median",
        feature: "statistics.mean",
        py: "[statistics.mean([2, 4, 4, 4, 5, 5, 7, 9]), statistics.median([1, 3, 5, 7])]",
        ts: "[stat.mean([2, 4, 4, 4, 5, 5, 7, 9]), stat.median([1, 3, 5, 7])]",
        lua: "table.array(stat.mean(table.array(2, 4, 4, 4, 5, 5, 7, 9)), stat.median(table.array(1, 3, 5, 7)))",
        c: "zx_list(zx_call(stat(mean), zx_list(2, 4, 4, 4, 5, 5, 7, 9)), zx_call(stat(median), zx_list(1, 3, 5, 7)))",
        tol: 1e-6
      },
      {
        id: "stdev-var",
        feature: "statistics.stdev",
        py: "[statistics.stdev([2, 4, 4, 4, 5, 5, 7, 9]), statistics.pvariance([2, 4, 4, 4, 5, 5, 7, 9])]",
        ts: "[stat.stdev([2, 4, 4, 4, 5, 5, 7, 9]), stat.pvariance([2, 4, 4, 4, 5, 5, 7, 9])]",
        lua: "table.array(stat.stdev(table.array(2, 4, 4, 4, 5, 5, 7, 9)), stat.pvariance(table.array(2, 4, 4, 4, 5, 5, 7, 9)))",
        c: "zx_list(zx_call(stat(stdev), zx_list(2, 4, 4, 4, 5, 5, 7, 9)), zx_call(stat(pvariance), zx_list(2, 4, 4, 4, 5, 5, 7, 9)))",
        tol: 1e-6
      },
      {
        id: "quantiles-corr",
        feature: "statistics.correlation",
        py: "[statistics.quantiles([1, 2, 3, 4, 5, 6, 7, 8]), statistics.correlation([1, 2, 3, 4], [2, 4, 6, 8])]",
        ts: "[stat.quantiles([1, 2, 3, 4, 5, 6, 7, 8]), stat.correlation([1, 2, 3, 4], [2, 4, 6, 8])]",
        lua: "table.array(stat.quantiles(table.array(1, 2, 3, 4, 5, 6, 7, 8)), stat.correlation(table.array(1, 2, 3, 4), table.array(2, 4, 6, 8)))",
        c: "zx_list(zx_call(stat(quantiles), zx_list(1, 2, 3, 4, 5, 6, 7, 8)), zx_call(stat(correlation), zx_list(1, 2, 3, 4), zx_list(2, 4, 6, 8)))",
        tol: 1e-6
      }
    ]
  },

  requests: {
    pyImports: [
      "import requests",
      "import urllib.parse",
      "import struct",
      "import functools, collections"
    ],
    mods: {
      req: "requests/requests.c",
      up: "python-urllib/urllib_parse.c",
      st: "python-struct/struct.c",
      fn: "python-itertools/functools.c",
      col: "python-collections/collections.c",
      v: "../tests/coverage/pylibs/java_values.c"
    },
    probes: [
      ...urllibCases,
      ...requestCases,
      {
        id: "request-prepare",
        feature: "Request",
        pySetup: [
          "p = requests.Request('POST', 'https://ziran.run/api', {}, None, None, {'q': 'c99 rocks'}, None, None, None, {'n': 2}).prepare()"
        ],
        py: "[p.method, p.url, p.headers['Content-Type']]",
        tsSetup: [
          "const p = req.Request('POST', 'https://ziran.run/api', {}, null, null, { q: 'c99 rocks' }, null, null, null, { n: 2 }).prepare();"
        ],
        ts: "[p.method, p.url, p.headers['Content-Type']]",
        luaSetup: [
          "local p = req.Request('POST', 'https://ziran.run/api', table.torecord({}), nil, nil, table.torecord({ q = 'c99 rocks' }), nil, nil, nil, table.torecord({ n = 2 })).prepare()"
        ],
        lua: "table.array(p.method, p.url, p.headers['Content-Type'])",
        cSetup: [
          'Value p = zx_method(zx_call(req(Request), "POST", "https://ziran.run/api", zx_object(), zx_null(), zx_null(), zx_props("q", "c99 rocks"), zx_null(), zx_null(), zx_null(), zx_props("n", 2)), "prepare");'
        ],
        c: 'zx_list(zx_get(p, "method"), zx_get(p, "url"), zx_get(zx_get(p, "headers"), "Content-Type"))'
      },
      {
        id: "codes",
        feature: "codes",
        py: "[requests.codes.ok, requests.codes.not_found]",
        ts: "[req.codes.ok, req.codes.not_found]",
        lua: "table.array(req.codes.ok, req.codes.not_found)",
        c: 'zx_list(zx_get(req(codes), "ok"), zx_get(req(codes), "not_found"))'
      },
      {
        id: "urlparse",
        feature: "urllib.parse.urlparse",
        pySetup: ["u = urllib.parse.urlparse('https://example.com:8080/a/b?x=1#top')"],
        py: "[u.scheme, u.netloc, u.path, u.query, u.fragment]",
        tsSetup: ["const u = up.urlparse('https://example.com:8080/a/b?x=1#top');"],
        ts: "[u.scheme, u.netloc, u.path, u.query, u.fragment]",
        luaSetup: ["local u = up.urlparse('https://example.com:8080/a/b?x=1#top')"],
        lua: "table.array(u[1], u[2], u[3], u[5], u[6])",
        cSetup: [
          'Value u = zx_call(up(urlparse), "https://example.com:8080/a/b?x=1#top");'
        ],
        c: 'zx_list(zx_get(u, "scheme"), zx_get(u, "netloc"), zx_get(u, "path"), zx_get(u, "query"), zx_get(u, "fragment"))'
      },
      {
        id: "urljoin",
        feature: "urllib.parse.urljoin",
        py: "urllib.parse.urljoin('https://ziran.run/docs/c99', '../coverage/python')",
        ts: "up.urljoin('https://ziran.run/docs/c99', '../coverage/python')",
        lua: "up.urljoin('https://ziran.run/docs/c99', '../coverage/python')",
        c: 'zx_call(up(urljoin), "https://ziran.run/docs/c99", "../coverage/python")'
      },
      {
        id: "quote-unquote",
        feature: "urllib.parse.quote",
        py: "[urllib.parse.quote('a b/c'), urllib.parse.unquote('a%20b%2Fc'), urllib.parse.urlencode({'k': 'v 1'})]",
        ts: "[up.quote('a b/c'), up.unquote('a%20b%2Fc'), up.urlencode({ k: 'v 1' })]",
        lua: "table.array(up.quote('a b/c'), up.unquote('a%20b%2Fc'), up.urlencode(table.torecord({ k = 'v 1' })))",
        c: 'zx_list(zx_call(up(quote), "a b/c"), zx_call(up(unquote), "a%20b%2Fc"), zx_call(up(urlencode), zx_props("k", "v 1")))'
      },
      {
        id: "parse-qs",
        feature: "urllib.parse.parse_qs",
        pySetup: ["qs = urllib.parse.parse_qs('a=1&a=2&b=hello+world')"],
        py: "[qs['a'], qs['b']]",
        tsSetup: ["const qs = up.parse_qs('a=1&a=2&b=hello+world');"],
        ts: "[qs.a, qs.b]",
        luaSetup: ["local qs = up.parse_qs('a=1&a=2&b=hello+world')"],
        lua: "table.array(qs.a, qs.b)",
        cSetup: ['Value qs = zx_call(up(parse_qs), "a=1&a=2&b=hello+world");'],
        c: 'zx_list(zx_get(qs, "a"), zx_get(qs, "b"))'
      }
    ]
  },

  numpy: {
    pyImports: [
      "import numpy as np",
      "import io",
      "import itertools",
      "import functools",
      "import operator as op"
    ],
    mods: {
      np: "numpy/numpy.c",
      streams: "python-io/io.c",
      st: "python-struct/struct.c",
      it: "python-itertools/itertools.c",
      fn: "python-itertools/functools.c",
      op: "python-itertools/operator.c",
      values: "../tests/coverage/pylibs/java_values.c"
    },
    probes: [
      ...numpyNamespaceCases,
      ...numpyDatesCases,
      ...numpyIndexCases,
      ...numpyIoCases,
      ...numpyJoinCases,
      ...numpyLinalgCases,
      ...numpyMathCases,
      ...numpyMethodsCases,
      ...numpyNumericCases,
      ...numpyOptionsCases,
      ...numpyOrderCases,
      ...numpyPolyCases,
      ...numpyReduceCases,
      ...numpyShapeCases,
      ...numpySignalCases,
      ...numpyTypesCases,
      {
        id: "array-shape",
        feature: "array",
        pySetup: ["a = np.array([[1, 2, 3], [4, 5, 6]])"],
        py: "[list(a.shape), a.ndim, a.size, a.tolist()]",
        tsSetup: ["const a = np.array([[1, 2, 3], [4, 5, 6]]);"],
        ts: "[a.shape, a.ndim, a.size, a.tolist()]",
        luaSetup: [
          "local a = np.array(table.array(table.array(1, 2, 3), table.array(4, 5, 6)))"
        ],
        lua: "table.array(a.shape, a.ndim, a.size, a.tolist())",
        cSetup: [
          "Value a = zx_call(np(array), zx_list(zx_list(1, 2, 3), zx_list(4, 5, 6)));"
        ],
        c: 'zx_list(zx_get(a, "shape"), zx_get(a, "ndim"), zx_get(a, "size"), zx_method(a, "tolist"))'
      },
      {
        id: "zeros-ones-arange",
        feature: "zeros",
        py: "[np.zeros([2, 2]).tolist(), np.ones(3).tolist(), np.arange(0, 6, 2).tolist(), np.linspace(0, 1, 5).tolist()]",
        ts: "[np.zeros([2, 2]).tolist(), np.ones(3).tolist(), np.arange(0, 6, 2).tolist(), np.linspace(0, 1, 5).tolist()]",
        lua: "table.array(np.zeros(table.array(2, 2)).tolist(), np.ones(3).tolist(), np.arange(0, 6, 2).tolist(), np.linspace(0, 1, 5).tolist())",
        c: 'zx_list(zx_method(zx_call(np(zeros), zx_list(2, 2)), "tolist"), zx_method(zx_call(np(ones), 3), "tolist"), zx_method(zx_call(np(arange), 0, 6, 2), "tolist"), zx_method(zx_call(np(linspace), 0, 1, 5), "tolist"))',
        tol: 1e-6
      },
      {
        id: "matmul-dot",
        feature: "matmul",
        pySetup: [
          "a = np.array([[1.0, 2.0], [3.0, 4.0]])",
          "b = np.array([[2.0, 0.0], [1.0, 2.0]])"
        ],
        py: "[(a @ b).tolist(), a.T.tolist(), float(np.dot([1, 2, 3], [4, 5, 6]))]",
        tsSetup: [
          "const a = np.array([[1, 2], [3, 4]]);",
          "const b = np.array([[2, 0], [1, 2]]);"
        ],
        ts: "[np.matmul(a, b).tolist(), a.T.tolist(), np.dot([1, 2, 3], [4, 5, 6])]",
        luaSetup: [
          "local a = np.array(table.array(table.array(1, 2), table.array(3, 4)))",
          "local b = np.array(table.array(table.array(2, 0), table.array(1, 2)))"
        ],
        lua: "table.array(np.matmul(a, b).tolist(), a.T.tolist(), np.dot(table.array(1, 2, 3), table.array(4, 5, 6)))",
        cSetup: [
          "Value a = zx_call(np(array), zx_list(zx_list(1.0, 2.0), zx_list(3.0, 4.0)));",
          "Value b = zx_call(np(array), zx_list(zx_list(2.0, 0.0), zx_list(1.0, 2.0)));"
        ],
        c: 'zx_list(zx_method(zx_call(np(matmul), a, b), "tolist"), zx_method(zx_get(a, "T"), "tolist"), zx_call(np(dot), zx_list(1, 2, 3), zx_list(4, 5, 6)))',
        tol: 1e-6
      },
      {
        id: "reductions",
        feature: "sum",
        pySetup: ["a = np.array([3.0, 1.0, 4.0, 2.0])"],
        py: "[float(np.sum(a)), float(np.mean(a)), float(np.std(a)), int(np.argmin(a)), int(np.argmax(a)), np.cumsum(a).tolist()]",
        tsSetup: ["const a = np.array([3, 1, 4, 2]);"],
        ts: "[np.sum(a), np.mean(a), np.std(a), np.argmin(a), np.argmax(a), np.cumsum(a).tolist()]",
        luaSetup: ["local a = np.array(table.array(3, 1, 4, 2))"],
        lua: "table.array(np.sum(a), np.mean(a), np.std(a), np.argmin(a), np.argmax(a), np.cumsum(a).tolist())",
        cSetup: ["Value a = zx_call(np(array), zx_list(3.0, 1.0, 4.0, 2.0));"],
        c: 'zx_list(zx_call(np(sum), a), zx_call(np(mean), a), zx_call(np(std), a), zx_call(np(argmin), a), zx_call(np(argmax), a), zx_method(zx_call(np(cumsum), a), "tolist"))',
        tol: 1e-6
      },
      {
        id: "reshape-sort",
        feature: "reshape",
        py: "[np.arange(6).reshape([2, 3]).tolist(), np.sort([3, 1, 4, 1, 5]).tolist(), np.unique([3, 1, 4, 1, 5]).tolist()]",
        ts: "[np.reshape(np.arange(6), [2, 3]).tolist(), np.sort([3, 1, 4, 1, 5]).tolist(), np.unique([3, 1, 4, 1, 5]).tolist()]",
        lua: "table.array(np.reshape(np.arange(6), table.array(2, 3)).tolist(), np.sort(table.array(3, 1, 4, 1, 5)).tolist(), np.unique(table.array(3, 1, 4, 1, 5)).tolist())",
        c: 'zx_list(zx_method(zx_call(np(reshape), zx_call(np(arange), 6), zx_list(2, 3)), "tolist"), zx_method(zx_call(np(sort), zx_list(3, 1, 4, 1, 5)), "tolist"), zx_method(zx_call(np(unique), zx_list(3, 1, 4, 1, 5)), "tolist"))',
        tol: 1e-6
      },
      {
        id: "linalg",
        feature: "numpy.linalg.solve",
        pySetup: ["a = np.array([[1.0, 2.0], [3.0, 4.0]])"],
        py: "[float(np.linalg.det(a)), float(np.linalg.norm([3.0, 4.0])), np.linalg.solve(a, [5.0, 11.0]).tolist(), np.linalg.inv(a).tolist()]",
        tsSetup: ["const a = np.array([[1, 2], [3, 4]]);"],
        ts: "[np.linalg.det(a), np.linalg.norm([3, 4]), np.linalg.solve(a, [5, 11]).tolist(), np.linalg.inv(a).tolist()]",
        luaSetup: [
          "local a = np.array(table.array(table.array(1, 2), table.array(3, 4)))"
        ],
        lua: "table.array(np.linalg.det(a), np.linalg.norm(table.array(3, 4)), np.linalg.solve(a, table.array(5, 11)).tolist(), np.linalg.inv(a).tolist())",
        cSetup: [
          "Value a = zx_call(np(array), zx_list(zx_list(1.0, 2.0), zx_list(3.0, 4.0)));"
        ],
        c: 'zx_list(zx_call(zx_get(np(linalg), "det"), a), zx_call(zx_get(np(linalg), "norm"), zx_list(3, 4)), zx_method(zx_call(zx_get(np(linalg), "solve"), a, zx_list(5, 11)), "tolist"), zx_method(zx_call(zx_get(np(linalg), "inv"), a), "tolist"))',
        tol: 1e-6
      }
    ]
  },

  itertools: {
    pyImports: ["import itertools, functools, operator"],
    mods: {
      it: "python-itertools/itertools.c",
      fn: "python-itertools/functools.c",
      np: "numpy/numpy.c",
      operator: "python-itertools/operator.c"
    },
    probes: [
      ...itertoolsCases,
      {
        id: "chain-islice",
        feature: "chain",
        py: "[list(itertools.chain([1, 2], [3, 4])), list(itertools.islice(itertools.count(10, 2), 4))]",
        ts: "[it.chain([1, 2], [3, 4]), it.islice(it.count(10, 2), 4)]",
        lua: "table.array(it.chain(table.array(1, 2), table.array(3, 4)), it.islice(it.count(10, 2), 4))",
        c: "zx_list(zx_call(it(chain), zx_list(1, 2), zx_list(3, 4)), zx_call(it(islice), zx_call(it(count), 10, 2), 4))"
      },
      {
        id: "combinatorics",
        feature: "combinations",
        py: "[list(itertools.combinations([1, 2, 3], 2)), list(itertools.permutations([1, 2], 2)), list(itertools.product([1, 2], ['a', 'b']))]",
        ts: "[it.combinations([1, 2, 3], 2), it.permutations([1, 2], 2), it.product([1, 2], ['a', 'b'])]",
        lua: "table.array(it.combinations(table.array(1, 2, 3), 2), it.permutations(table.array(1, 2), 2), it.product(table.array(1, 2), table.array('a', 'b')))",
        c: 'zx_list(zx_call(it(combinations), zx_list(1, 2, 3), 2), zx_call(it(permutations), zx_list(1, 2), 2), zx_call(it(product), zx_list(1, 2), zx_list("a", "b")))'
      },
      {
        id: "accumulate-pairwise",
        feature: "accumulate",
        py: "[list(itertools.accumulate([1, 2, 3, 4])), list(itertools.pairwise([10, 20, 30])), list(itertools.batched([1, 2, 3, 4, 5], 2))]",
        ts: "[it.accumulate([1, 2, 3, 4]), it.pairwise([10, 20, 30]), it.batched([1, 2, 3, 4, 5], 2)]",
        lua: "table.array(it.accumulate(table.array(1, 2, 3, 4)), it.pairwise(table.array(10, 20, 30)), it.batched(table.array(1, 2, 3, 4, 5), 2))",
        c: "zx_list(zx_call(it(accumulate), zx_list(1, 2, 3, 4)), zx_call(it(pairwise), zx_list(10, 20, 30)), zx_call(it(batched), zx_list(1, 2, 3, 4, 5), 2))"
      },
      {
        id: "functools-reduce",
        feature: "functools.reduce",
        py: "[functools.reduce(lambda a, b: a * b, [1, 2, 3, 4]), functools.partial(lambda x, y: x + y, 10)(5)]",
        ts: "[fn.reduce((a: number, b: number) => a * b, [1, 2, 3, 4]), fn.partial((x: number, y: number) => x + y, 10)(5)]",
        lua: "table.array(fn.reduce(function(a, b) return a * b end, table.array(1, 2, 3, 4)), fn.partial(function(x, y) return x + y end, 10)(5))",
        cSetup: ["Value p = zx_call(fn(partial), np(add), 10);"],
        c: "zx_list(zx_call(fn(reduce), np(multiply), zx_list(1, 2, 3, 4)), zx_call(p, 5))"
      }
    ]
  },

  argparse: {
    pyImports: ["import argparse, io, functools"],
    mods: {
      ap: "python-argparse/argparse.c",
      streams: "python-io/io.c",
      fn: "python-itertools/functools.c"
    },
    probes: [
      ...argparseCases,
      {
        id: "parse-args",
        feature: "ArgumentParser.parse_args",
        pySetup: [
          "p = argparse.ArgumentParser(prog='ziran')",
          "p.add_argument('entry')",
          "p.add_argument('-n', '--count', type=int, default=1)",
          "p.add_argument('-v', '--verbose', action='store_true')",
          "ns = p.parse_args(['main.py', '--count', '4', '-v'])"
        ],
        py: "[ns.entry, ns.count, ns.verbose]",
        tsSetup: [
          "const p = ap.ArgumentParser({ prog: 'ziran' });",
          "p.add_argument('entry');",
          "p.add_argument('-n', '--count', { type: Number, default: 1 });",
          "p.add_argument('-v', '--verbose', { action: 'store_true' });",
          "const ns = p.parse_args(['main.py', '--count', '4', '-v']);"
        ],
        ts: "[ns.entry, ns.count, ns.verbose]",
        luaSetup: [
          "local p = ap.ArgumentParser(table.torecord({ prog = 'ziran' }))",
          "p.add_argument('entry')",
          "p.add_argument('-n', '--count', table.torecord({ type = tonumber, default = 1 }))",
          "p.add_argument('-v', '--verbose', table.torecord({ action = 'store_true' }))",
          "local ns = p.parse_args(table.array('main.py', '--count', '4', '-v'))"
        ],
        lua: "table.array(ns.entry, ns.count, ns.verbose)",
        cSetup: [
          'Value p = zx_call(ap(ArgumentParser), zx_props("prog", "ziran"));',
          'zx_method(p, "add_argument", "entry");',
          'zx_method(p, "add_argument", "-n", "--count", zx_props("default", 1, "type", "int"));',
          'zx_method(p, "add_argument", "-v", "--verbose", zx_props("action", "store_true"));',
          'Value ns = zx_method(p, "parse_args", zx_list("main.py", "--count", "4", "-v"));'
        ],
        c: 'zx_list(zx_get(ns, "entry"), zx_get(ns, "count"), zx_get(ns, "verbose"))'
      },
      {
        id: "subparsers",
        feature: "ArgumentParser.add_subparsers",
        pySetup: [
          "p = argparse.ArgumentParser(prog='ziran')",
          "sub = p.add_subparsers(dest='cmd')",
          "b = sub.add_parser('build')",
          "b.add_argument('--target', default='zx')",
          "ns = p.parse_args(['build', '--target', 'native'])"
        ],
        py: "[ns.cmd, ns.target]",
        tsSetup: [
          "const p = ap.ArgumentParser({ prog: 'ziran' });",
          "const sub = p.add_subparsers({ dest: 'cmd' });",
          "const b = sub.add_parser('build');",
          "b.add_argument('--target', { default: 'zx' });",
          "const ns = p.parse_args(['build', '--target', 'native']);"
        ],
        ts: "[ns.cmd, ns.target]",
        luaSetup: [
          "local p = ap.ArgumentParser(table.torecord({ prog = 'ziran' }))",
          "local sub = p.add_subparsers(table.torecord({ dest = 'cmd' }))",
          "local b = sub.add_parser('build')",
          "b.add_argument('--target', table.torecord({ default = 'zx' }))",
          "local ns = p.parse_args(table.array('build', '--target', 'native'))"
        ],
        lua: "table.array(ns.cmd, ns.target)",
        cSetup: [
          'Value p = zx_call(ap(ArgumentParser), zx_props("prog", "ziran"));',
          'Value sub = zx_method(p, "add_subparsers", zx_props("dest", "cmd"));',
          'Value b = zx_method(sub, "add_parser", "build");',
          'zx_method(b, "add_argument", "--target", zx_props("default", "zx"));',
          'Value ns = zx_method(p, "parse_args", zx_list("build", "--target", "native"));'
        ],
        c: 'zx_list(zx_get(ns, "cmd"), zx_get(ns, "target"))'
      },
      {
        id: "known-args",
        feature: "ArgumentParser.parse_known_args",
        pySetup: [
          "p = argparse.ArgumentParser(prog='ziran')",
          "p.add_argument('--mode', default='fast')"
        ],
        py: "[[ns.mode, extra] for ns, extra in [p.parse_known_args(['--mode', 'safe', '--extra', '1'])]][0]",
        tsSetup: [
          "const p = ap.ArgumentParser({ prog: 'ziran' });",
          "p.add_argument('--mode', { default: 'fast' });",
          "const res = p.parse_known_args(['--mode', 'safe', '--extra', '1']);"
        ],
        ts: "[res[0].mode, res[1]]",
        luaSetup: [
          "local p = ap.ArgumentParser(table.torecord({ prog = 'ziran' }))",
          "p.add_argument('--mode', table.torecord({ default = 'fast' }))",
          "local res = p.parse_known_args(table.array('--mode', 'safe', '--extra', '1'))"
        ],
        lua: "table.array(res[1].mode, res[2])",
        cSetup: [
          'Value p = zx_call(ap(ArgumentParser), zx_props("prog", "ziran"));',
          'zx_method(p, "add_argument", "--mode", zx_props("default", "fast"));',
          'Value res = zx_method(p, "parse_known_args", zx_list("--mode", "safe", "--extra", "1"));'
        ],
        c: 'zx_list(zx_get(zx_get(res, 0), "mode"), zx_get(res, 1))'
      }
    ]
  },

  tkinter: {
    pyImports: ["import tkinter", "import tkinter.ttk", "import tkinter.messagebox"],
    mods: {
      tk: "tkinter/tkinter.c",
      ttk: "tkinter/tkinter_ttk.c",
      mb: "tkinter/tkinter_messagebox.c"
    },
    probes: [
      {
        id: "tk-window-title-geometry",
        feature: "Tk.title",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "root.title('Ziran Tk')",
          "root.geometry('420x260+10+20')",
          "out = [root.title(), root.winfo_class()]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "root.title('Ziran Tk');",
          "root.geometry('420x260+10+20');",
          "const out = [root.title(), root.winfo_class()];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "root.title('Ziran Tk')",
          "root.geometry('420x260+10+20')",
          "local out = table.array(root.title(), root.winfo_class())",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          'zx_method(root, "title", "Ziran Tk");',
          'zx_method(root, "geometry", "420x260+10+20");',
          'Value out = zx_list(zx_method(root, "title"), zx_method(root, "winfo_class"));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-label-stringvar",
        feature: "StringVar",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "sv = tkinter.StringVar(root, value='Hello')",
          "lbl = tkinter.Label(root, textvariable=sv)",
          "lbl.pack()",
          "sv.set('World')",
          "out = [sv.get(), lbl.cget('text')]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const sv = tk.StringVar(root, { value: 'Hello' });",
          "const lbl = tk.Label(root, { textvariable: sv });",
          "lbl.pack();",
          "sv.set('World');",
          "const out = [sv.get(), lbl.cget('text')];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local sv = tk.StringVar(root, table.torecord({ value = 'Hello' }))",
          "local lbl = tk.Label(root, table.torecord({ textvariable = sv }))",
          "lbl.pack()",
          "sv.set('World')",
          "local out = table.array(sv.get(), lbl.cget('text'))",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          'Value sv = zx_call(tk(StringVar), root, "Hello");',
          'Value lbl = zx_call(tk(Label), root, zx_props("textvariable", sv));',
          'zx_method(lbl, "pack");',
          'zx_method(sv, "set", "World");',
          'Value out = zx_list(zx_method(sv, "get"), zx_method(lbl, "cget", "text"));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-checkbutton-intvar",
        feature: "Checkbutton",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "iv = tkinter.IntVar(root, value=0)",
          "cb = tkinter.Checkbutton(root, text='Enable', variable=iv)",
          "cb.pack()",
          "before = iv.get()",
          "cb.invoke()",
          "after = iv.get()",
          "out = [before, after, cb.cget('text')]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const iv = tk.IntVar(root, 0);",
          "const cb = tk.Checkbutton(root, { text: 'Enable', variable: iv });",
          "cb.pack();",
          "const before = iv.get();",
          "cb.invoke();",
          "const out = [before, iv.get(), cb.cget('text')];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local iv = tk.IntVar(root, 0)",
          "local cb = tk.Checkbutton(root, table.torecord({ text = 'Enable', variable = iv }))",
          "cb.pack()",
          "local before = iv.get()",
          "cb.invoke()",
          "local out = table.array(before, iv.get(), cb.cget('text'))",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          "Value iv = zx_call(tk(IntVar), root, 0);",
          'Value cb = zx_call(tk(Checkbutton), root, zx_props("text", "Enable", "variable", iv));',
          'zx_method(cb, "pack");',
          'Value before = zx_method(iv, "get");',
          'zx_method(cb, "invoke");',
          'Value out = zx_list(before, zx_method(iv, "get"), zx_method(cb, "cget", "text"));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-entry-edit",
        feature: "Entry",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "e = tkinter.Entry(root)",
          "e.insert(0, 'abcxyz')",
          "e.delete(3, 6)",
          "e.insert('end', '!')",
          "res = e.get()",
          "root.destroy()"
        ],
        py: "res",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const e = tk.Entry(root);",
          "e.insert(0, 'abcxyz');",
          "e.delete(3, 6);",
          "e.insert('end', '!');",
          "const res = e.get();",
          "root.destroy();"
        ],
        ts: "res",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local e = tk.Entry(root)",
          "e.insert(0, 'abcxyz')",
          "e.delete(3, 6)",
          "e.insert('end', '!')",
          "local res = e.get()",
          "root.destroy()"
        ],
        lua: "res",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          "Value e = zx_call(tk(Entry), root);",
          'zx_method(e, "insert", 0, "abcxyz");',
          'zx_method(e, "delete", 3, 6);',
          'zx_method(e, "insert", "end", "!");',
          'Value res = zx_method(e, "get");',
          'zx_method(root, "destroy");'
        ],
        c: "res"
      },
      {
        id: "tk-text-widget",
        feature: "Text",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "t = tkinter.Text(root)",
          "t.insert('1.0', 'line1\\nline2')",
          "out = [t.get('1.0', '1.5'), t.get('2.0', 'end-1c'), t.index('end-1c')]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const t = tk.Text(root);",
          "t.insert('1.0', 'line1\\nline2');",
          "const out = [t.get('1.0', '1.5'), t.get('2.0', 'end-1c'), t.index('end-1c')];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local t = tk.Text(root)",
          "t.insert('1.0', 'line1\\nline2')",
          "local out = table.array(t.get('1.0', '1.5'), t.get('2.0', 'end-1c'), t.index('end-1c'))",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          "Value t = zx_call(tk(Text), root);",
          'zx_method(t, "insert", "1.0", "line1\\nline2");',
          'Value out = zx_list(zx_method(t, "get", "1.0", "1.5"), zx_method(t, "get", "2.0", "end-1c"), zx_method(t, "index", "end-1c"));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-listbox-scale",
        feature: "Listbox",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "lb = tkinter.Listbox(root)",
          "lb.insert('end', 'alpha', 'beta', 'gamma')",
          "sc = tkinter.Scale(root, from_=0, to=50)",
          "sc.set(25)",
          "out = [lb.size(), list(lb.get(0, 1)), sc.get()]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const lb = tk.Listbox(root);",
          "lb.insert('end', 'alpha', 'beta', 'gamma');",
          "const sc = tk.Scale(root, { from_: 0, to: 50 });",
          "sc.set(25);",
          "const out = [lb.size(), lb.get(0, 1), sc.get()];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local lb = tk.Listbox(root)",
          "lb.insert('end', 'alpha', 'beta', 'gamma')",
          "local sc = tk.Scale(root, table.torecord({ from_ = 0, to = 50 }))",
          "sc.set(25)",
          "local out = table.array(lb.size(), lb.get(0, 1), sc.get())",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          "Value lb = zx_call(tk(Listbox), root);",
          'zx_method(lb, "insert", "end", "alpha", "beta", "gamma");',
          'Value sc = zx_call(tk(Scale), root, zx_props("from_", 0, "to", 50));',
          'zx_method(sc, "set", 25);',
          'Value out = zx_list(zx_method(lb, "size"), zx_method(lb, "get", 0, 1), zx_method(sc, "get"));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-canvas-shapes",
        feature: "Canvas.create_rectangle",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "cv = tkinter.Canvas(root, width=200, height=120)",
          "r = cv.create_rectangle(10, 20, 50, 60, fill='blue')",
          "cv.move(r, 5, 10)",
          "out = [cv.type(r), cv.coords(r), list(cv.find_all()), cv.itemcget(r, 'fill')]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const cv = tk.Canvas(root, { width: 200, height: 120 });",
          "const r = cv.create_rectangle(10, 20, 50, 60, { fill: 'blue' });",
          "cv.move(r, 5, 10);",
          "const out = [cv.type(r), cv.coords(r), cv.find_all(), cv.itemcget(r, 'fill')];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local cv = tk.Canvas(root, table.torecord({ width = 200, height = 120 }))",
          "local r = cv.create_rectangle(10, 20, 50, 60, table.torecord({ fill = 'blue' }))",
          "cv.move(r, 5, 10)",
          "local out = table.array(cv.type(r), cv.coords(r), cv.find_all(), cv.itemcget(r, 'fill'))",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          'Value cv = zx_call(tk(Canvas), root, zx_props("width", 200, "height", 120));',
          'Value r = zx_method(cv, "create_rectangle", 10, 20, 50, 60, zx_props("fill", "blue"));',
          'zx_method(cv, "move", r, 5, 10);',
          'Value out = zx_list(zx_method(cv, "type", r), zx_method(cv, "coords", r), zx_method(cv, "find_all"), zx_method(cv, "itemcget", r, "fill"));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-ttk-widgets",
        feature: "tkinter.ttk.Combobox",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "cb = tkinter.ttk.Combobox(root, values=['c99', 'ts', 'lua'])",
          "cb.current(1)",
          "pb = tkinter.ttk.Progressbar(root, maximum=100)",
          "pb.step(40)",
          "st = tkinter.ttk.Style(root)",
          "st.configure('TButton', foreground='teal')",
          "out = [cb.get(), cb.current(), float(pb.cget('value')), st.lookup('TButton', 'foreground')]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const cb = ttk.Combobox(root, { values: ['c99', 'ts', 'lua'] });",
          "cb.current(1);",
          "const pb = ttk.Progressbar(root, { maximum: 100 });",
          "pb.step(40);",
          "const st = ttk.Style(root);",
          "st.configure('TButton', { foreground: 'teal' });",
          "const out = [cb.get(), cb.current(), pb.cget('value'), st.lookup('TButton', 'foreground')];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local cb = ttk.Combobox(root, table.torecord({ values = table.array('c99', 'ts', 'lua') }))",
          "cb.current(1)",
          "local pb = ttk.Progressbar(root, table.torecord({ maximum = 100 }))",
          "pb.step(40)",
          "local st = ttk.Style(root)",
          "st.configure('TButton', table.torecord({ foreground = 'teal' }))",
          "local out = table.array(cb.get(), cb.current(), pb.cget('value'), st.lookup('TButton', 'foreground'))",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          'Value cb = zx_call(ttk(Combobox), root, zx_props("values", zx_list("c99", "ts", "lua")));',
          'zx_method(cb, "current", 1);',
          'Value pb = zx_call(ttk(Progressbar), root, zx_props("maximum", 100));',
          'zx_method(pb, "step", 40);',
          "Value st = zx_call(ttk(Style), root);",
          'zx_method(st, "configure", "TButton", zx_props("foreground", "teal"));',
          'Value out = zx_list(zx_method(cb, "get"), zx_method(cb, "current"), zx_method(pb, "cget", "value"), zx_method(st, "lookup", "TButton", "foreground"));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-ttk-notebook-tree",
        feature: "tkinter.ttk.Notebook",
        pySetup: [
          "root = tkinter.Tk()",
          "root.withdraw()",
          "nb = tkinter.ttk.Notebook(root)",
          "f1 = tkinter.ttk.Frame(nb)",
          "f2 = tkinter.ttk.Frame(nb)",
          "nb.add(f1, text='One')",
          "nb.add(f2, text='Two')",
          "nb.select(1)",
          "tv = tkinter.ttk.Treeview(root, columns=['lang'])",
          "iid = tv.insert('', 'end', text='Ziran')",
          "out = [len(nb.tabs()), len(tv.get_children())]",
          "root.destroy()"
        ],
        py: "out",
        tsSetup: [
          "const root = tk.Tk();",
          "root.withdraw();",
          "const nb = ttk.Notebook(root);",
          "const f1 = ttk.Frame(nb);",
          "const f2 = ttk.Frame(nb);",
          "nb.add(f1, { text: 'One' });",
          "nb.add(f2, { text: 'Two' });",
          "nb.select(1);",
          "const tv = ttk.Treeview(root, { columns: ['lang'] });",
          "tv.insert('', 'end', { text: 'Ziran' });",
          "const out = [nb.tabs().length, tv.get_children().length];",
          "root.destroy();"
        ],
        ts: "out",
        luaSetup: [
          "local root = tk.Tk()",
          "root.withdraw()",
          "local nb = ttk.Notebook(root)",
          "local f1 = ttk.Frame(nb)",
          "local f2 = ttk.Frame(nb)",
          "nb.add(f1, table.torecord({ text = 'One' }))",
          "nb.add(f2, table.torecord({ text = 'Two' }))",
          "nb.select(1)",
          "local tv = ttk.Treeview(root, table.torecord({ columns = table.array('lang') }))",
          "tv.insert('', 'end', table.torecord({ text = 'Ziran' }))",
          "local out = table.array(#nb.tabs(), #tv.get_children())",
          "root.destroy()"
        ],
        lua: "out",
        cSetup: [
          "Value root = zx_call(tk(Tk));",
          'zx_method(root, "withdraw");',
          "Value nb = zx_call(ttk(Notebook), root);",
          "Value f1 = zx_call(ttk(Frame), nb);",
          "Value f2 = zx_call(ttk(Frame), nb);",
          'zx_method(nb, "add", f1, zx_props("text", "One"));',
          'zx_method(nb, "add", f2, zx_props("text", "Two"));',
          'zx_method(nb, "select", 1);',
          'Value tv = zx_call(ttk(Treeview), root, zx_props("columns", zx_list("lang")));',
          'zx_method(tv, "insert", "", "end", zx_props("text", "Ziran"));',
          'Value out = zx_list(zx_number(zx_length(zx_method(nb, "tabs"))), zx_number(zx_length(zx_method(tv, "get_children"))));',
          'zx_method(root, "destroy");'
        ],
        c: "out"
      },
      {
        id: "tk-end-and-messagebox-constants",
        feature: "END",
        py: "[tkinter.END, tkinter.messagebox.OK, tkinter.messagebox.YES, tkinter.messagebox.NO]",
        ts: "[tk.END, mb.OK, mb.YES, mb.NO]",
        lua: "table.array(tk.END, mb.OK, mb.YES, mb.NO)",
        c: "zx_list(tk(END), mb(OK), mb(YES), mb(NO))"
      }
    ]
  }
};
