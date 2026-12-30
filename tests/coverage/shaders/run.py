"""Compare the public C99 validation result with independent parsers."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
from signatures import arguments

LANG, SCRATCH = sys.argv[1:]
HERE = Path(__file__).resolve().parent
PROBE = Path(SCRATCH) / 'shader-probe'
subprocess.run(['cc', '-std=c99', '-pedantic-errors', str(HERE / 'probe.c'), '-o', PROBE], check=True)
GL = LANG == 'glsl'
if GL:
    rev = 'f0bd0257c308b9a26562c1a30c4748a0219cc951'
    tool = Path(os.environ.get('GLSLANG', Path.home() / '.cache/ziran/glslang' / rev / 'glslang'))
    if hashlib.sha256(tool.read_bytes()).hexdigest() != 'baff3320c852646d8a79735e021821bc38fab1e9cbb8912b4960eb3e4313ebf0':
        raise ValueError('Unexpected glslang executable')


def glslang(stage, source):
    suffix = {'vertex': 'vert', 'fragment': 'frag', 'compute': 'comp', 'geometry': 'geom',
              'tess_control': 'tesc', 'tess_evaluation': 'tese'}[stage]
    file = Path(SCRATCH) / ('probe.' + suffix)
    file.write_text(source)
    options = ['-V', '-o', Path(SCRATCH) / 'probe.spv'] if 'subpassLoad(' in source else ['-l']
    result = subprocess.run([tool, *options, file], capture_output=True, text=True, timeout=10)
    if result.returncode and (result.returncode not in (2, 3) or 'ERROR:' not in result.stdout):
        raise RuntimeError(result.stderr + result.stdout)
    return result.returncode == 0


def tint(sources):
    command = ['npm', 'exec', '--yes', '--package=webgpu@0.6.2', '--', 'node', HERE / 'tint.mjs']
    output = subprocess.check_output(command, input=json.dumps(sources), text=True, timeout=120)
    verdicts = json.loads(output)
    if len(verdicts) != len(sources) or not all(isinstance(v, bool) for v in verdicts):
        raise ValueError('Incomplete Tint results')
    return verdicts


cases = []


def case(feature, src, stage='compute', prefix='', complete=False, positive=False):
    if not complete:
        head = 'void main()' if GL else ('@fragment fn main()' if stage == 'fragment' else '@compute @workgroup_size(1) fn main()')
        if stage == 'geometry':
            prefix += 'layout(points) in;layout(points,max_vertices=1) out;'
        if GL and stage == 'compute':
            prefix += 'layout(local_size_x=1) in;\n'
        src = prefix + head + '{' + src + '}'
    if GL:
        src = ('#version 460 compatibility\n' if feature.startswith(('builtin.texture1D', 'builtin.texture2D', 'builtin.texture3D', 'builtin.textureCube', 'builtin.shadow', 'builtin.ftransform')) else '#version 460\n') + src
    cases.append((feature, src, stage, positive))


case('arithmetic', 'float x=1.+2.*3.;' if GL else 'let x=1.+2.*3.;')
case('constant', 'const int k=2;' if GL else 'const k=2;')
case('switch', 'switch(1){case 1:break;default:break;}' if GL else 'switch 1 {case 1:{break;} default:{break;}}')
case('parameter', 'int x=f(2);' if GL else 'let x=f(2);',
     prefix='int f(int x){return x;}' if GL else 'fn f(x:i32)->i32{return x;}')
case('sampler', '', prefix='uniform sampler2D tex;' if GL else '@group(0) @binding(0) var s:sampler;')
case('atomic', 'atomicAdd(a,1u);' if GL else 'atomicStore(&a,1u);',
     prefix='shared uint a;' if GL else 'var<workgroup> a:atomic<u32>;')
if GL:
    case('version', '', prefix='#version 460\n')
    case('tessellation-control', 'layout(vertices=3) out;void main(){gl_TessLevelOuter[0]=1.;}',
         'tess_control', complete=True)
    case('tessellation-evaluation', 'layout(triangles) in;void main(){gl_Position=gl_in[0].gl_Position;}',
         'tess_evaluation', complete=True)
else:
    case('pointer', 'var x:i32;let p=&x;*p=2;')
    case('enable', '', prefix='enable invalid_extension;')
    case('diagnostic', '', prefix='diagnostic(off,derivative_uniformity);')
    case('requires', '', prefix='requires invalid_extension;')
case('vertex', 'void main(){gl_Position=vec4(1.);}' if GL else
     '@vertex fn main()->@builtin(position) vec4f{return vec4f(1.);}', 'vertex', complete=True)
case('fragment', 'out vec4 c;void main(){c=vec4(1.);}' if GL else
     '@fragment fn main()->@location(0) vec4f{return vec4f(1.);}', 'fragment', complete=True)
case('compute', '')
case('discard', 'discard;')
case('break', 'break;')
case('syntax', 'return')
case('comment', '/* comment */ // line\n')
case('branch', 'if(true){return;}')
case('branch', 'if(1){return;}')
case('literal', 'float a=1e-2;' if GL else 'let a=1e-2;')
case('scalar', 'float a=1.0;' if GL else 'var a:f32=1.0;')
case('vector', 'vec3 v=vec3(1.);' if GL else 'let v=vec3f(1.);')
case('matrix', 'mat2 m=mat2(1.);' if GL else 'let m=mat2x2f(vec2f(1.),vec2f(2.));')
case('array', 'int a[2];a[0]=1;' if GL else 'var a:array<i32,2>;a[0]=1;')
case('indexing', 'int a[2];a[true]=1;' if GL else 'var a:array<i32,2>;a[true]=1;')
case('swizzle', 'vec2 v=vec3(1.).xy;' if GL else 'let v=vec3f(1.).xy;')
case('swizzle', 'float v=vec2(1.).z;' if GL else 'let v=vec2f(1.).z;')
case('type-mismatch', 'float a=true;' if GL else 'var a:f32=true;')
case('assignment', 'const int a=1;a=2;' if GL else 'let a=1;a=2;')
case('conversion', 'float a=float(1);' if GL else 'let a=f32(1);')
case('duplicate', 'int a;int a;' if GL else 'var a:i32;var a:i32;')
case('undefined', 'missing();')
case('scope', '{int a;}a=1;' if GL else '{var a:i32;}a=1;')
case('return-type', 'return 1;')
case('loop', 'for(int i=0;i<4;i++){}' if GL else 'for(var i=0;i<4;i++){}')
case('structure', 'S s=S(1.);' if GL else 'let s=S(1.);',
     prefix='struct S{float a;};' if GL else 'struct S{a:f32,}\n')
if GL:
    case('geometry', 'layout(points) in;layout(points,max_vertices=1) out;void main(){EmitVertex();EndPrimitive();}', 'geometry', complete=True)
    case('macro', 'int i=N;', prefix='#define N 2\n')
    case('conditional', '\n#if 0\ninvalid;\n#endif\n')
else:
    case('const-assert', 'const_assert false;')
    case('continuing', 'loop{break;continuing{}}')
for fn in ('abs acos asin atan ceil cos cosh degrees exp exp2 floor fract log log2 radians round sign '
           'sin sinh sqrt tan tanh trunc').split():
    case('builtin.' + fn, ('float v=' if GL else 'let result=') + fn + '(0.5);', positive=True)
    case('builtin.' + fn, ('float v=' if GL else 'let v=') + fn + '();')
wgsl_void = {'atomicStore', 'textureStore', 'storageBarrier', 'textureBarrier', 'workgroupBarrier'}
calls = arguments(GL)
covered = {row[0] for row in cases}
for row in json.loads((HERE.parent / LANG / 'inventory.json').read_text())['features']:
    feature = row['id']
    if not feature.startswith('builtin.') or feature in covered:
        continue
    name = row['name']
    args, prefix, stage = calls.get(name, ('0.5', '', 'compute'))
    if not GL and name.startswith(('subgroup', 'quad')):
        prefix = 'enable subgroups;' + prefix
    callee = {'bitcast': 'bitcast<u32>', 'bufferView': 'bufferView<u32>',
              'bufferArrayView': 'bufferArrayView<array<u32>>'}.get(name, name)
    assignment = '' if GL or name in wgsl_void else 'let result='
    body = f'{assignment}{callee}({args});'
    case(feature, body, stage, prefix, positive=True)
    if not GL and name == 'textureSampleBaseClampToEdge':
        case(feature, body, stage, calls['textureSample'][1], positive=True)
if not GL:
    raw = calls['bufferLength'][1]
    case('builtin.bufferLength', 'let result=bufferLength(a);', prefix=raw)
    case('builtin.bufferView', 'let result=bufferView<bool>(&a,0u);', prefix=raw)
    case('builtin.bufferArrayView', 'let result=bufferArrayView<u32>(&a,0u,4u);', prefix=raw)
    case('builtin.subgroupElect', 'let result=subgroupElect(1u);', prefix='enable subgroups;')
    case('builtin.textureSampleBaseClampToEdge', 'let result=textureSampleBaseClampToEdge(t,s);',
         'fragment', calls['textureSampleBaseClampToEdge'][1])

verdicts = ([glslang(stage, src) for _, src, stage, _ in cases] if GL else
            tint([src for _, src, _, _ in cases]))
results = []
for (feature, src, stage, positive), accepted in zip(cases, verdicts):
    expected = 'accept' if accepted else 'reject'
    actual = subprocess.check_output([PROBE, LANG, stage, src], text=True, timeout=5).strip()
    status = 'pass' if expected == actual else 'fail'
    if positive and expected == 'reject':
        status = 'unresolved'
    results.append(dict(id=f'{feature}/{len(results)+1}', feature=feature, status=status,
                        expected=expected, actual=actual, backends={'c99/native': status},
                        detail=f'Reference {expected}, Ziran {actual}. {src}'))
print(json.dumps(results))
