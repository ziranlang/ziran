#!/usr/bin/env python3
"""What an array answers and accepts at an index that it does not have itself: from
Array.prototype, a class, a proxy or no parent. The expected text is Node's."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r'''
const log: string[] = [];
const say = (name: string, value: unknown) => log.push(name + "=" + String(value));
const plain: any[] = [1];
say("past end", plain[4]);
plain[1] = 2; plain[5] = 6;
say("grown", plain.length + ":" + (3 in plain) + ":" + plain[3]);
const holes: any[] = [1, , 3];
say("hole", holes[1] + ":" + (1 in holes)); holes[1] = 7; say("filled", holes.join());
const kept: any[] = [undefined, 1]; say("undefined", (0 in kept) + ":" + kept[0]); kept[0] = 5; say("set undefined", kept.join());
const proto: any = Array.prototype;
proto[2] = "parent";
const a: any[] = [0, 1];
say("inherited", a[2]); say("own", (2 in a) + ":" + a.hasOwnProperty(2)); a[2] = "mine"; say("covered", a[2]);
const h: any[] = [0, 1, , 3]; say("hole inherits", h[2]);
delete proto[2]; say("gone", ([0, 1] as any[])[2]);
let got: any = null;
Object.defineProperty(Object.prototype, "7", { set(v: any) { got = v; }, get() { return "getter"; }, configurable: true });
const b: any[] = []; b[7] = "x"; say("setter", got + ":" + b.length + ":" + b[7]);
delete (Object.prototype as any)[7];
b[7] = "x"; say("no setter", b.length + ":" + b[7]);
Object.defineProperty(proto, "1", { value: 9, writable: false, configurable: true });
const c: any[] = [0]; try { c[1] = 5; say("read-only", "written"); } catch (e) { say("read-only", (e as Error).constructor.name); }
say("read-only value", c[1] + ":" + c.length);
delete proto[1];
class List extends Array { get 3(): any { return "class"; } }
const d: any = new List(); say("subclass", d[3] + ":" + d[4]); d[4] = 1; say("subclass length", d.length);
const seen: string[] = [];
const e: any[] = [];
Object.setPrototypeOf(e, new Proxy({}, { get(_: any, k: any) { seen.push("get " + String(k)); return "p"; }, set(_: any, k: any, v: any) { seen.push("set " + String(k) + v); return true; } }));
say("proxy", e[0]); e[0] = 3; say("proxy set", seen.join() + ":" + e.length);
const f: any[] = []; Object.setPrototypeOf(f, null); say("no parent", f[0]); f[0] = 1; say("no parent set", f[0]);
const g: any[] = []; Object.setPrototypeOf(g, ["zero", "one"]); say("array parent", g[1] + ":" + g[2]); g[1] = "own"; say("array parent set", g[1] + ":" + g.length);
const fixed = Object.freeze([1, 2]) as any[]; try { fixed[2] = 3; } catch (e) { say("frozen", (e as Error).constructor.name); } say("frozen length", fixed.length);
say("large", (plain[4294967294] as any) + ":" + plain[123456789]);
console.log(log.join("\n"));
'''
EXPECTED = '''\
past end=undefined
grown=6:false:undefined
hole=undefined:false
filled=1,7,3
undefined=true:undefined
set undefined=5,1
inherited=parent
own=true:false
covered=mine
hole inherits=parent
gone=undefined
setter=x:0:getter
no setter=8:x
read-only=TypeError
read-only value=9:1
subclass=class:undefined
subclass length=5
proxy=p
proxy set=get 0,set 03:0
no parent=undefined
no parent set=1
array parent=one:undefined
array parent set=own:2
frozen=TypeError
frozen length=2
large=undefined:undefined
'''


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    compiler = ROOT / 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='array-parents-') as temp:
        source = Path(temp) / 'main.ts'
        source.write_text(SOURCE)
        native = Path(temp) / 'native'
        subprocess.run([compiler, 'build', source, '--target', 'native', '-o', native],
                       check=True, env=env, stdout=subprocess.DEVNULL)
        for name, command in (('interpreted', [compiler, 'run', source]), ('native', [native])):
            output = subprocess.run(command, check=True, text=True, capture_output=True, env=env).stdout
            assert output == EXPECTED, f'{name}:\n{output}'
            print(f'PASS {name}')


main()
