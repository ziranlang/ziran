"""Narrow benchmark ABI shared by the offline LLVM and Cranelift probes."""
from dataclasses import dataclass


class Unsupported(Exception):
    pass


def require(condition, reason):
    if not condition:
        raise Unsupported(reason)


@dataclass
class Kernel:
    index: int
    kind: int
    steps: list
    binding: tuple | None


def lower(index, fn, sig):
    """Keep heap values in a ZX frame. No borrowed pointer survives a call into ZX."""
    require(not fn['captures'] and sig['convention'] == 0 and sig['result'] in ('dyn', 'f64'),
            'captures, convention or return')
    params = sig['parameters']
    kinds = [['f64', 'f64'], ['fn', 'f64', 'f64'], ['object', 'f64']]
    require(params in kinds, 'parameter types')
    kind = kinds.index(params)
    blocks = fn['blocks']
    require([p['type'] for p in blocks[0]['parameters']] == params, 'entry signature')
    # Merge blocks receive their live values as SSA block parameters. The
    # plan IR carries each one as a cell: created up front, written on
    # every incoming edge from that edge's argument, read by the body.
    carry = {}
    for block in blocks[1:]:
        for p in block['parameters']:
            require(p['type'] in ('f64', 'dyn'), 'block parameter types')
            carry[p['id']] = p['type']
    ops = [i for block in blocks for i in block['instructions']]
    globals_used = {tuple(i['operands']) for i in ops if i['op'] == 'global.get'}
    binding = None
    if globals_used:
        require(kind == 0 and len(globals_used) == 1, 'multiple call sources')
        kind = 1
        binding = globals_used.pop()
    # A single allocation dominates its uses in the verified graph. No
    # loop can replace the frame slot while an earlier reference is live.
    arrays = [i for i in ops if i.get('intrinsic') == 'ARRAY']
    if arrays:
        require(kind == 1 and binding is None and len(arrays) == 1, 'allocation shape')
        kind = 3
    steps = []
    values = {}
    cells = set()
    incoming = {}
    # Step fields are (opcode, destination, lhs, rhs, extra). Most opcodes
    # follow ops01.h. 0 opens a block, 2 reads an ABI parameter, 37 invokes
    # the guarded scalar target, and 41 is a checked unsigned byte read.
    # 42-45 call the frame's allocation, callback, read and throw helpers.
    def emit(op, dst=0, a=0, b=0, c=0):
        steps.append((op, dst, a, b, c))

    # Cell reads load into fresh temporaries: one parameter may be read at
    # several points, and every load must observe the cell's current value.
    register = max(
        [p['id'] for block in blocks for p in block['parameters']] +
        [i.get('result', 0) for block in blocks for i in block['instructions']] +
        [o for block in blocks for i in block['instructions'] for o in i['operands']] +
        [o for block in blocks for i in block['instructions']
         for e in i.get('edges', []) for o in e.get('arguments', [])]) + 1

    def read(src, expected='f64'):
        require(src in values, f'expected {expected}')
        value = values[src]
        if value[0] == 'cell':
            nonlocal register
            emit(33, register, value[1])
            register += 1
            return register - 1
        require(value[0] == expected, f'expected {expected}')
        return value[1]

    for number, block in enumerate(blocks):
        emit(0, number)
        if not number:
            for p in block['parameters']:
                key = p['id']
                values[key] = (p['type'], key)
                if p['type'] == 'f64':
                    emit(2, key, key + (4 if kind == 3 else int(binding is not None or kind == 2)))
            for key in carry:
                emit(32, key)
                cells.add(key)
        else:
            for p in block['parameters']:
                values[p['id']] = ('cell', p['id'])
        # Only initialized local numeric cells are admissible. A back edge
        # may not invalidate any incoming definition assumed by this block.
        initialized = set(incoming.get(number, ()))
        for i in block['instructions']:
            op, args, dst = i['op'], i['operands'], i.get('result', 0)
            result = 'f64'
            if op == 'undefined':
                result = 'undefined'
            elif op == 'box' or op == 'unbox':
                require(args[0] in values, 'forward reference')
                value = values[args[0]]
                resolved = ('f64', value[1]) if value[0] == 'cell' else value
                require(op != 'unbox' or resolved[0] == i['type'], 'coercion')
                values[dst] = value
                continue
            elif op == 'const' and i['type'] == 'f64':
                emit(1, dst, *args)
            elif op in ('add', 'sub', 'mul', 'fdiv', 'neg') and i['type'] == 'f64':
                emit(i['opcode'], dst, *map(read, args))
            elif op == 'compare' and args[0] in PREDICATES:
                emit(27, dst, read(args[1]), read(args[2]), args[0])
                result = 'bool'
            elif op == 'global.get':
                result = 'fn'
            elif op == 'cell.new' and number == 0:
                read(args[0], 'undefined')
                cells.add(dst)
                emit(32, dst)
                continue
            elif op in ('cell.set', 'cell.renew') and args[0] in cells:
                cell, src = args
                if values.get(src, ('',))[0] == 'undefined':
                    initialized.discard(cell)
                else:
                    emit(34, 0, cell, read(src))
                    initialized.add(cell)
                continue
            elif op == 'cell.get' and args[0] in initialized:
                emit(33, dst, args[0])
            elif i.get('intrinsic') == 'BINARY' and args[1] in (0, 1, 8):
                left, right = map(read, args[2:])
                if args[1] == 8:
                    result = 'bool'
                    emit(27, dst, left, right, 10)
                else:
                    emit(12 + args[1], dst, left, right)
            elif i.get('intrinsic') == 'UNARY' and args[1] == 0:
                emit(29, dst, read(args[2], 'bool'))
                result = 'bool'
            elif i.get('intrinsic') == 'ARRAY' and kind == 3 and len(args) == 3:
                emit(42, dst, read(args[1]), read(args[2]))
                result = 'root'
            elif i.get('intrinsic') == 'CALL' and kind == 3 and len(args) == 4:
                read(args[1], 'fn')
                read(args[2], 'root')
                emit(43, dst, read(args[3]))
            elif i.get('intrinsic') == 'GET' and kind == 3 and len(args) == 3:
                read(args[1], 'root')
                emit(44, dst, read(args[2]))
            elif op == 'throw' and kind == 3 and len(args) == 1:
                read(args[0], 'root')
                emit(45)
                continue
            elif i.get('intrinsic') == 'CALL' and kind == 1 and len(args) == 4:
                read(args[1], 'fn')
                emit(37, dst, read(args[2]), read(args[3]))
            elif op == 'call' and kind == 1 and binding is not None and len(args) == 3:
                # A direct call to a module-level target: the operands carry
                # the static function index plus the two unboxed arguments,
                # and the image slot binding supplies the checked closure.
                emit(37, dst, read(args[1]), read(args[2]))
            elif i.get('intrinsic') == 'GET' and kind == 2 and len(args) == 3:
                read(args[1], 'object')
                emit(41, dst, read(args[2]))
            elif op in ('jump', 'branch'):
                targets = [edge['target'] for edge in i['edges']]
                for target in targets:
                    require(target != 0, 'entry back edge')
                    require(kind != 3 or target > number, 'loop with allocation')
                    if target <= number:
                        require(target in incoming and incoming[target] <= initialized,
                                'cell invalidated on back edge')
                    else:
                        incoming.setdefault(target, initialized.copy()).intersection_update(initialized)
                for edge in i['edges']:
                    for p, arg in zip(blocks[edge['target']]['parameters'], edge['arguments']):
                        emit(34, 0, p['id'], read(arg))
                        initialized.add(p['id'])
                if op == 'jump':
                    emit(80, 0, *targets)
                else:
                    emit(81, 0, read(args[0], 'bool'), *targets)
                continue
            elif op == 'return' and len(args) == 1:
                emit(82, 0, read(args[0]))
                continue
            else:
                raise Unsupported(i.get('intrinsic', op))
            values[dst] = (result, dst)
    require(kind != 2 or any(s[0] == 41 for s in steps), 'unrecognized object')
    require(kind != 1 or any(s[0] == 37 for s in steps), 'unused target')
    return Kernel(index, kind, steps, binding)


PREDICATES = {0: 'oeq', 1: 'une', 10: 'olt', 11: 'ole', 12: 'ogt', 13: 'oge'}
ARITHMETIC = {12: 'fadd', 13: 'fsub', 14: 'fmul', 19: 'fdiv'}


def llvm(kernel):
    params = ['double %p0, double %p1', 'ptr %p0, double %p1, double %p2',
              'ptr %p0, i64 %p1, double %p2, ptr %p3',
              'ptr %p0, ptr %p1, ptr %p2, ptr %p3, ptr %p4, double %p5, double %p6'][kernel.kind]
    lines = [f'define double @kernel_{kernel.index}({params}) {{']
    emit = lines.append
    v = {}
    for op, d, a, b, c in kernel.steps:
        dst = f'%v{d}'
        if op == 0:
            emit(f'b{d}:')
        elif op == 1:
            v[d] = f'0x{b:08X}{a:08X}'
        elif op == 2:
            v[d] = f'%p{a}'
        elif op == 32:
            emit(f'  %cell{d} = alloca double')
        elif op == 34:
            emit(f'  store double {v[b]}, ptr %cell{a}')
        elif op == 80:
            emit(f'  br label %b{a}')
        elif op == 81:
            emit(f'  br i1 {v[a]}, label %b{b}, label %b{c}')
        elif op == 82:
            emit(f'  ret double {v[a]}')
        else:
            if op in ARITHMETIC:
                expr = f'{ARITHMETIC[op]} double {v[a]}, {v[b]}'
            elif op == 27:
                expr = f'fcmp {PREDICATES[c]} double {v[a]}, {v[b]}'
            elif op == 28:
                expr = f'fneg double {v[a]}'
            elif op == 29:
                expr = f'xor i1 {v[a]}, true'
            elif op == 33:
                expr = f'load double, ptr %cell{a}'
            elif op == 37:
                expr = f'call double %p0(double {v[a]}, double {v[b]})'
            elif 42 <= op <= 45:
                x = v[a] if op != 45 else '0.0'
                y = v[b] if op == 42 else '0.0'
                expr = f'call double %p{op - 41}(ptr %p0, double {x}, double {y})'
                if op == 45:
                    emit(f'  {expr}')
                    emit('  unreachable')
                    continue
            elif op == 41:
                emit(f'  %i{d} = call i64 @llvm.fptoui.sat.i64.f64(double {v[a]})')
                emit(f'  %back{d} = uitofp i64 %i{d} to double')
                emit(f'  %exact{d} = fcmp oeq double {v[a]}, %back{d}')
                emit(f'  %bound{d} = icmp ult i64 %i{d}, %p1')
                emit(f'  %ok{d} = and i1 %exact{d}, %bound{d}')
                emit(f'  br i1 %ok{d}, label %read{d}, label %fail')
                emit(f'read{d}:')
                emit(f'  %addr{d} = getelementptr i8, ptr %p0, i64 %i{d}')
                emit(f'  %byte{d} = load i8, ptr %addr{d}')
                expr = f'uitofp i8 %byte{d} to double'
            else:
                raise ValueError(op)
            emit(f'  {dst} = {expr}')
            v[d] = dst
    if kernel.kind == 2:
        emit('fail:\n  store i8 1, ptr %p3\n  ret double 0.0')
    emit('}')
    return '\n'.join(lines)


def typed_c(kernel):
    """Isolate shared narrowing from instruction selection with a C99 control."""
    params = ['double p0, double p1', 'double (*p0)(double, double), double p1, double p2',
              'const unsigned char *p0, size_t p1, double p2, unsigned char *p3',
              'void *p0, Effect *p1, Effect *p2, Effect *p3, Effect *p4, double p5, double p6'][kernel.kind]
    lines = [f'double kernel_{kernel.index}({params}) {{']
    emit = lines.append
    binary = {12: '+', 13: '-', 14: '*', 19: '/'}
    compare = {0: '==', 1: '!=', 10: '<', 11: '<=', 12: '>', 13: '>='}
    for op, d, a, b, c in kernel.steps:
        if op == 0:
            emit(f'b{d}: ;')
        elif op == 1:
            emit(f'  uint64_t bits{d} = UINT64_C(0x{b:08x}{a:08x});')
            emit(f'  double v{d}; memcpy(&v{d}, &bits{d}, sizeof(double));')
        elif op == 2:
            emit(f'  double v{d} = p{a};')
        elif op in binary:
            emit(f'  double v{d} = v{a} {binary[op]} v{b};')
        elif op == 27:
            emit(f'  int v{d} = v{a} {compare[c]} v{b};')
        elif op == 28:
            emit(f'  double v{d} = -v{a};')
        elif op == 29:
            emit(f'  int v{d} = !v{a};')
        elif op == 32:
            emit(f'  double cell{d};')
        elif op == 33:
            emit(f'  double v{d} = cell{a};')
        elif op == 34:
            emit(f'  cell{a} = v{b};')
        elif op == 37:
            emit(f'  double v{d} = p0(v{a}, v{b});')
        elif 42 <= op <= 45:
            x = f'v{a}' if op != 45 else '0.0'
            y = f'v{b}' if op == 42 else '0.0'
            emit(f'  double v{d} = p{op - 41}(p0, {x}, {y});')
            if op == 45:
                emit('  __builtin_unreachable();')
        elif op == 41:
            emit(f'  if (!(v{a} >= 0 && v{a} < 0x1p64)) goto fail;')
            emit(f'  size_t i{d} = (size_t)v{a};')
            emit(f'  if ((double)i{d} != v{a} || i{d} >= p1) goto fail;')
            emit(f'  double v{d} = p0[i{d}];')
        elif op == 80:
            emit(f'  goto b{a};')
        elif op == 81:
            emit(f'  if (v{a}) goto b{b}; else goto b{c};')
        elif op == 82:
            emit(f'  return v{a};')
        else:
            raise ValueError(op)
    if kernel.kind == 2:
        emit('fail: *p3 = 1; return 0;')
    emit('}')
    return '\n'.join(lines)
