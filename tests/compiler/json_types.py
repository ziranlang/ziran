#!/usr/bin/env python3
"""JSON declarations and core parseJson use the explicit compatibility module."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT=Path(__file__).resolve().parents[2]

POSITIVE=r"""
import {print, parseJson as readJson} from "ziran";
const J = JSON;
const parse = J.parse;
const stringify = J.stringify;
const safe = readJson;
function shadow(JSON: {parse: (text: string) => number}): number {
  return JSON.parse("local");
}
export function main(): void {
  const text: string = stringify({a: 7});
  const number: number = parse(text).a;
  const parsed = safe(text);
  const ok: boolean = parsed.ok;
  const error: string = parsed.error;
  const value: unknown = parsed.value;
  print(number);
  print(ok);
  print(error === "");
  print(typeof value);
  print(safe("[1,]").ok);
  print(J === globalThis.JSON);
  print(shadow({parse: text => text.length}));
  const revived: number = J.parse('{"n":2}', (key, value, context) => value).n;
  print(revived);
  const replaced: string = J.stringify({a:1,b:2}, ["a"], 0);
  print(replaced);
}
"""

NEGATIVE = [
  ('JSON.parse(123);', 'TS2345'),
  ('const J=JSON; J.parse(false);', 'TS2345'),
  ('JSON.parse();', 'TS2554'),
  ('JSON.parse("{}",42);', 'TS2345'),
  ('const n:number=JSON.stringify(1);', 'TS2322'),
  ('const f=JSON.stringify; const n:number=f({a:1});', 'TS2322'),
  ('JSON.stringify({a:1},42);', 'TS2345'),
  ('JSON.stringify(1,undefined,true);', 'TS2345'),
  ('parseJson(1);', 'TS2345'),
  ('const p=parseJson("{}"); const n:number=p.ok;', 'TS2322'),
  ('const p=parseJson("{}"); const n:number=p.error;', 'TS2322'),
  ('const p=parseJson("{}"); p.value.any;', ('TS18046','TS2571')),
  ('parseJson("{}").missing;', 'TS2339'),
  ('JSON.missing();', 'TS2339'),
]

def main():
  compiler=ROOT/'build/ziran-compile'
  env=dict(os.environ,ZIRAN_ROOT=str(ROOT))
  def command(*args):
    return subprocess.run([str(compiler),*map(str,args)],cwd=ROOT,env=env,
      text=True,capture_output=True,timeout=180)
  with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as temporary:
    work=Path(temporary)
    positive=work/'json-positive.ts'
    positive.write_text(POSITIVE)
    result=command('check',positive)
    assert result.returncode==0,result.stdout+result.stderr
    for i,(body,codes) in enumerate(NEGATIVE):
      source=work/f'json-negative-{i}.ts'
      source.write_text('import {parseJson} from "ziran";\n'+body+'\n')
      result=command('check',source)
      diagnostics=result.stdout+result.stderr
      codes=(codes,) if isinstance(codes,str) else codes
      assert result.returncode and any(code in diagnostics for code in codes),(i,diagnostics)
    image=ROOT/'build/js-json-types.zx'
    result=command('build',positive,'-o',image)
    assert result.returncode==0,result.stdout+result.stderr
    result=subprocess.run([str(ROOT/'build/zx-core'),str(image)],cwd=ROOT,env=env,
      text=True,capture_output=True,timeout=30)
    assert result.returncode==0,result.stderr
    assert result.stdout=='7\ntrue\ntrue\nobject\nfalse\ntrue\n5\n2\n{"a":1}\n',result.stdout
  print(f'JSON declarations: positive check, {len(NEGATIVE)} negative diagnostics, native aliases/envelope pass')

if __name__=='__main__':
  main()
