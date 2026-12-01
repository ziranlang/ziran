const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const createPlayground = require(process.env.ZIRAN_PLAYGROUND_RUNTIME || '../site/assets/playground-runtime.js');

async function main() {
  let output = [], diagnostics = [], stages = [];
  global.postMessage = message => stages.push(message.stage);
  const runtime = await createPlayground({
    print: line => output.push(line),
    printErr: line => diagnostics.push(line)
  });
  function run(source) {
    output = []; diagnostics = []; stages = [];
    runtime.FS.writeFile('/playground.zi', source);
    const status = runtime.ccall('RunSource', 'number', [], []);
    return {status, output: output.join('\n'), diagnostics: diagnostics.join('\n'), stages};
  }
  const examples = [
    ['hello', 'Hello, World!'],
    ['score', '42'],
    ['text_demo', '1'],
    ['fizzbuzz', null],
    ['functions', null]
  ];
  for (const [name, expected] of examples) {
    const result = run(fs.readFileSync(path.join(__dirname, '../examples', name + '.zi'), 'utf8'));
    assert.equal(result.status, 0, name + ': ' + result.diagnostics);
    if (expected !== null) assert.equal(result.output, expected, name);
    assert.deepEqual(result.stages, ['check', 'build', 'run']);
  }
  assert.equal(run('Answer :: () -> s64 { return 9007199254740993; }').output, '9007199254740993');
  for (const [type, value] of [['s8', '-128'], ['s16', '-32768'], ['s32', '-2147483648'],
      ['s64', '-9223372036854775808'], ['u8', '255'], ['u16', '65535'],
      ['u32', '4294967295'], ['u64', '18446744073709551615']]) {
    const result = run(`Answer :: () -> ${type} { return ${value}; }`);
    assert.equal(result.status, 0, type + ': ' + result.diagnostics);
    assert.equal(result.output, value, type);
  }
  assert.equal(run('Answer :: () -> u64 { return (cast(u64)1 << 63) | cast(u64)123; }').output,
      '9223372036854775931');
  assert.equal(run('main :: () -> u64 { return 18446744073709551615; }').output,
      '18446744073709551615');
  assert.equal(run('VALUE :: #run 1099511627776;\nAnswer :: () -> s64 { return VALUE; }').output, '1099511627776');
  assert.equal(run('main :: () { print("自然\\n"); }').output, '自然');
  assert.equal(run('main :: () { print("%\\n", 3.14159); }').output, '3.14159');
  const invalid = run('Answer :: () -> s32 { return missing_value; }');
  assert.notEqual(invalid.status, 0);
  assert.match(invalid.diagnostics, /missing_value/);
  assert.equal(invalid.output, '');
  const syntax = run('Tag :: enum s32 { First; Last }\nmain :: () {');
  assert.notEqual(syntax.status, 0);
  assert.match(syntax.diagnostics, /unterminated/);
  const noEntry = run('Other :: () -> s32 { return 1; }');
  assert.notEqual(noEntry.status, 0);
  assert.match(noEntry.diagnostics, /entry procedure/);
  const bounded = run('main :: () { while true { } }');
  assert.notEqual(bounded.status, 0);
  assert.match(bounded.diagnostics, /portable execution failed: stopped after 1000000 steps/);
  assert.equal(run('Answer :: () -> s32 { return 17; }').output, '17', 'A failed run must not poison the next run');
  async function runTypeScript(source) {
    output = []; diagnostics = []; stages = [];
    runtime.FS.writeFile('/playground.tsx', source);
    const status = await runtime.runTypeScript();
    return {status, output: output.join('\n'), diagnostics: diagnostics.join('\n'), stages};
  }
  const tsx = 'interface Props { value: s32; }\n' +
    'function Double(props: Props): s32 { return props.value + props.value; }\n' +
    'export function Answer(): s32 { return <Double value={21n} />; }\n';
  const typed = await runTypeScript(tsx);
  assert.equal(typed.status, 0, typed.diagnostics);
  assert.equal(typed.output, '42');
  assert.deepEqual(typed.stages, ['check', 'build', 'run']);
  const managed = `interface Cell { count: number }
export function Answer(): boolean {
  const cell: Cell = {count: 41};
  const alias: Cell = cell;
  alias.count = 42;
  return cell.count === 42;
}`;
  const managedAnswer = await runTypeScript(managed);
  assert.equal(managedAnswer.status, 0, managedAnswer.diagnostics);
  assert.equal(managedAnswer.output, '1');
  assert.deepEqual(managedAnswer.stages, ['check', 'build', 'run']);
  const main = await runTypeScript(managed + '\nexport function main(): boolean { return !Answer(); }');
  assert.equal(main.status, 0, main.diagnostics);
  assert.equal(main.output, '0');
  diagnostics = [];
  assert.equal(await runtime.buildBundle('/', '/std', '/playground.tsx', 'playground', 'Answer', '', '/managed.zx'),
    0, diagnostics.join('\n'));
  assert.ok(runtime.FS.stat('/managed.zx').size > 100);
  const badType = await runTypeScript(tsx.replace('21n', '21'));
  assert.notEqual(badType.status, 0);
  assert.match(badType.diagnostics, /playground\.tsx:3:\d+: TS\d+/);
  assert.equal((await runTypeScript(tsx.replace('21n', '12n'))).output, '24');
  const integer = await runTypeScript('export function Answer(): s32 { const value: s32 = -7n; return value / 2n + value % 2n; }');
  assert.equal(integer.status, 0, integer.diagnostics);
  assert.equal(integer.output, '-4');
  const overflow = await runTypeScript('export function Answer(): u8 {\n    return 256n;\n}');
  assert.notEqual(overflow.status, 0);
  assert.match(overflow.diagnostics, /playground\.tsx:2:5:.*integer literal does not fit u8/);
  assert.deepEqual(overflow.stages, ['check']);
  const contracts = await runTypeScript(`import {checks, modify, run, typeInfo} from "ziran:contracts";
function Retain<T>(value: T): T {
    modify(typeInfo<T>().size === 4n);
    return value;
}
const WordSize = run(typeInfo<s32>().size);
export function Answer(): s32 { return checks(Retain(s32(WordSize))); }`);
  assert.equal(contracts.status, 0, contracts.diagnostics);
  assert.equal(contracts.output, '4');
  assert.deepEqual(contracts.stages, ['check', 'build', 'run']);
  const misplacedRun = await runTypeScript(`import {run} from "ziran:contracts";
export function Answer(): s32 { return s32(run(4n)); }`);
  assert.notEqual(misplacedRun.status, 0);
  assert.match(misplacedRun.diagnostics, /playground\.tsx:2:\d+: ts2zi\.contract\.run:/);
  assert.deepEqual(misplacedRun.stages, []);
  assert.equal(misplacedRun.output, '');
  assert.equal(run('Answer :: () -> s32 { return 18; }').output, '18');
  console.log('Playground runtime: examples, imports, 64-bit integers, compile-time values, UTF-8, floats, diagnostics, execution limits, and recovery passed');
}
main().catch(error => { console.error(error); process.exitCode = 1; });
