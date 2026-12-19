"""Lower pinned wasm2c output into the portable C99 subset consumed by ZX01."""
from pathlib import Path
import re

from indirect import lower_indirect

HERE = Path(__file__).resolve().parent


def adapt(path, case, samples=5, warmups=3, *, external=False):
    raw = path.read_text()
    head, sep, body = raw.rpartition('  return NULL;\n}')
    if not sep or 'FUNC_PROLOGUE' not in body:
        raise ValueError('Unrecognized wasm2c output')
    boundary = case['id'].startswith('calls/')
    if boundary and not external:
        raise ValueError('Host boundary requires an equivalent external call')
    if external and (not boundary or len(case['args']) != 1):
        raise ValueError('Expected a one-argument external boundary fixture')
    # Decide once from the instructions. No workload names or sample results
    # participate in the choice of linear-memory representation.
    float_memory = bool(re.search(r'f(?:32|64)_(?:load|store)_default32\(', body))
    pieces = ['#define GUEST_FLOAT_MEMORY 1'] if float_memory else []
    pieces.append((HERE / 'guest.h').read_text())
    if external and case['id'] == 'calls/wasm-to-host':
        # The identity lives in the embedding process, not in guest code.
        # Keep this call opaque to guest optimization and count it in the host.
        body, imports = re.subn(
            r'w2c_env_host_id\(instance->w2c_env_instance, (\w+)\)',
            r'(u32)zxv_as_number(zxv_call1(bench_host_identity, zx(\1)))', body)
        if imports != 1:
            raise ValueError('Expected exactly one imported identity call site')
        pieces.append('''static zx_value bench_host_identity;
void bench_set_host(zx_value function) { bench_host_identity = function; }
''')
    if '_reinterpret_' in body:
        pieces.append((HERE / "bits.h").read_text())
    init = []
    memory = re.search(r'wasm_rt_allocate_memory\(&instance->\w+, (\d+), (\d+), 0, 65536\);', head)
    if memory:
        init.append(f'page_limit = {memory[2]}; allocate_memory({memory[1]});')
    globals_ = re.findall(r'^  (u32|u64|f32|f64) (w2c_\w+);', path.with_suffix('.h').read_text(), re.M)
    for typ, name in globals_:
        pieces.append(f'static {typ} {name};')
    initializer = re.search(r'static void init_globals\(.*?\) \{(.*?)\n}',head,re.S)
    if initializer:
        init.append(initializer[1].replace('instance->', ''))
    for name, values in re.findall(r'static const u8 (data_segment_data_\w+)\[\] = \{(.*?)\n};',head,re.S):
        data = bytes(int(v, 16) for v in re.findall(r'0x([0-9a-fA-F]{2})', values))
        encoded = ''.join(f'\\{v:03o}' for v in data)
        pieces.append(f'static const char {name}[] = "{encoded}";')
    for offset, source, count in re.findall(r'^  LOAD_DATA\(instance->\w+, (\w+), (\w+), (\d+)\);',head,re.M):
        init.append(f'load_data({offset}, {source}, {count});')
    if sum('load_data(' in row for row in init) != head.count('LOAD_DATA(instance->'):
        raise ValueError('Unsupported data initialization')
    instantiate = re.search(r'void wasm2c_guest_instantiate\(.*?\) \{(.*?)\n}',head,re.S)
    if instantiate:
        init.extend(f'{name}();' for name in re.findall(r'^  (w2c_guest_\w+)\(instance\);',instantiate[1],re.M))
    dispatchers = []
    if 'CALL_INDIRECT(' in body:
        body, dispatchers = lower_indirect(head, body)
    # A single instance per process. Preserve every guest body, including helpers.
    body = re.sub(r'#if WASM_RT_USE_SEGUE_FOR_THIS_MODULE\n[^#]*#endif', '',body)
    body = re.sub(r'w2c_guest\* instance(?:, )?', '', body)
    body = re.sub(r'\(instance(?=, |\))(?:, )?', '(', body)
    body = re.sub(r'  FUNC_(?:PROLOGUE|EPILOGUE);', '',body)
    body = re.sub(r'wasm_rt_grow_memory\(&instance->\w+, ', 'grow(',body)
    body = re.sub(r'instance->\w+\.pages', 'pages',body)
    body = body.replace('instance->', '')
    body = re.sub(r'I(32|64)_TRUNC_([SU])_F(?:32|64)\(',lambda m:f'({m[2].lower()}{m[1]})(',body)
    def access(m):
        kind, width, op, bits, sign, address, value = m.groups()
        if not memory:
            raise ValueError('Missing linear memory')
        size = bits or width
        if kind == 'i' and size == '64':
            return f'store64({address}, {value})' if op == 'store' else f'load64({address})'
        result = ('f' if kind == 'f' else 'u') + width
        scalar = ('f' if kind == 'f' else 'u') + size
        if float_memory:
            if kind == 'f':
                if op == 'store':
                    return f'zxv_call3(setf{size}, zx({address}), zx(({scalar}){value}), zx(1))'
                return f'({result})zxv_as_number(zxv_call2(getf{size}, zx({address}), zx(1)))'
            short = 'i' if sign == '_s' else 'u'
            if op == 'store':
                return f'zxv_call3(set{short}{size}, zx({address}), zx(({scalar}){value}), zx(1))'
            raw = f'zxv_as_number(zxv_call2(get{short}{size}, zx({address}), zx(1)))'
        else:
            if op == 'store':
                if size == '8':
                    return f'memory[{address}] = (u8){value}'
                return f'store{size}({address}, ({scalar}){value})'
            raw = f'memory[{address}]' if size == '8' else f'load{size}({address})'
        if sign == '_s':
            raw = f'(s{size}){raw}'
        return f'({result}){raw}'
    body = re.sub(r'([if])(32|64)_(load|store)(8|16|32)?(_[su])?_default32\(&\w+, \(u64\)(\(\w+\)(?: \+ \d+u?)?)(?:, (\w+))?\)',access,body)
    entry = re.search(rf'/\* export: \'{re.escape(case["export"])}\' \*/\nu32 \w+\([^{{]*\) \{{.*?u32 ret = (\w+)\(instance',head,re.S)
    if not entry:
        raise ValueError('Expected an i32 export')
    for signature in re.findall(r'^(?:u32|u64|f32|f64|void) w2c_guest_\w+\([^)]*\) \{',body,re.M):
        pieces.append('static '+signature[:-2]+';')
    pieces.extend(dispatchers)
    pieces.append(body)
    if external:
        # The native driver initializes once, then times public zx_call().
        # Running this image with the normal CLI must not emit fake samples.
        pieces.append(f'''void bench_initialize(void) {{ {' '.join(init)} }}
u32 bench_call(u32 argument) {{ return {entry[1]}(argument); }}
int main(void) {{ return 0; }}
''')
        return '\n'.join(pieces)
    args = ', '.join(str(x)+'u' for x in case['args'])
    pieces.append(f'''int main(void) {{
      {' '.join(init)}
      zx_value timer = zxv_new_bytes(zx(16));
      for(int i = -{warmups}; i < {samples}; i++) {{
        double before = timestamp(timer);
        u32 result = {entry[1]}({args});
        double elapsed = timestamp(timer) - before;
        zxv_print(zxv_json_stringify(zx_props("value", result, "ns", elapsed)));
      }}
      return 0;
    }}''')
    return '\n'.join(pieces)
