"""Lower the pinned wasm2c single-instance, static funcref table to C99."""
import re


# WABT's numeric scalar C types uniquely identify the corresponding Wasm types.
SCALAR = r'(?:u32|u64|f32|f64)'
RESULT = rf'({SCALAR}|void)'
PARAMETERS = rf'((?:, {SCALAR})*)'
PROTOTYPE = re.compile(
    rf'^static {RESULT} (w2c_guest_\w+)\(w2c_guest\*{PARAMETERS}\);$', re.M)
CALL = re.compile(
    rf'CALL_INDIRECT\(instance->(?P<table>\w+), {RESULT} \(\*\)\(void\*{PARAMETERS}\), '
    r'(w2c_guest_\w+), (?P<index>\w+), '
    r'instance->(?P=table)\.data\[(?P=index)\]\.module_instance((?:, \w+)*)\)')


def static_table(head):
    initializer = re.search(r'static void init_tables\(w2c_guest\* instance\) \{\n(.*?)\n}',
                            head, re.S)
    if not initializer:
        raise ValueError('Expected a locally defined funcref table')
    allocation, *loads = initializer[1].split('\n')
    table = re.fullmatch(r'  wasm_rt_allocate_funcref_table\(&instance->(\w+), (\d+), \d+\);',
                         allocation)
    if not table:
        raise ValueError('Unsupported funcref table allocation')
    name, size = table[1], int(table[2])
    segments = {}
    for segment, data in re.findall(
            r'static const wasm_elem_segment_expr_t (\w+)\[\] = \{\n(.*?)\n};', head, re.S):
        entries = []
        for line in data.splitlines():
            if line == '  {RefNull, NULL, NULL, {NULL}, 0},':
                entries.append(None)
                continue
            ref = re.fullmatch(r'  \{RefFunc, (\w+), \(wasm_rt_function_ptr_t\)wrap_(w2c_guest_\w+), '
                               r'\{NULL\}, 0\},', line)
            if not ref:
                raise ValueError('Unsupported funcref element')
            entries.append(ref.groups())
        segments[segment] = entries

    # Apply active segments in order. A later ref.null can clear an earlier slot.
    slots = {}
    for line in loads:
        load = re.fullmatch(r'  funcref_table_init\(&instance->(\w+), (\w+), (\d+), (\d+)u, '
                            r'(\d+), (\d+), instance\);', line)
        if not load or load[1] != name or load[2] not in segments:
            raise ValueError('Unsupported funcref table initialization')
        entries = segments[load[2]]
        length, dest, source, count = map(int, load.groups()[2:])
        if length != len(entries) or source + count > length or dest + count > size:
            raise ValueError('Invalid funcref segment bounds')
        for index, entry in enumerate(entries[source:source + count], dest):
            slots[index] = entry
    return name, slots


def dispatcher(name, signature, targets):
    result, params = signature
    args = [f'a{i}' for i in range(len(params))]
    formals = ['u32 slot'] + [f'{typ} {arg}' for typ, arg in zip(params, args)]
    lines = [f'static {result} {name}({", ".join(formals)}) {{', '  switch (slot) {']
    for index, target in targets:
        lines.append(f'    case {index}u:')
        call = f'{target}({", ".join(args)});'
        if result == 'void':
            lines.extend([f'      {call}', '      return;'])
        else:
            lines.append(f'      return {call}')
    # Only in-bounds slots of the exact requested signature have cases. Null,
    # out-of-range and wrong-type calls all terminate the guest before dispatch.
    lines.extend(['    default:', '      abort();', '  }', '}'])
    return '\n'.join(lines)


def lower_indirect(head, body):
    table, slots = static_table(head)
    # Compare wasm2c's structural type keys, never type indices or arity alone.
    keys = dict(re.findall(r'^FUNC_TYPE_T\((\w+)\) = "([^"]+)";', head, re.M))
    prototypes = {name: (result, params) for result, name, params in PROTOTYPE.findall(head)}
    signatures = {}

    def signature(key, result, params):
        if key not in keys:
            raise ValueError('Unknown funcref type')
        canonical = keys[key]
        types = result, tuple(params.split(', ')[1:])
        if signatures.setdefault(canonical, types) != types:
            raise ValueError('Inconsistent funcref signature')
        return canonical

    targets = {}
    for index, entry in slots.items():
        if entry is not None:
            key, target = entry
            if target not in prototypes:
                raise ValueError('Expected a local scalar funcref target')
            sig = signature(key, *prototypes[target])
            targets.setdefault(sig, []).append((index, target))

    dispatchers = {}

    def rewrite(match):
        name, result, params, key, index, args = match.groups()
        sig = signature(key, result, params)
        if name != table or args.count(',') != len(signatures[sig][1]):
            raise ValueError('Invalid call_indirect operands')
        function = dispatchers.setdefault(sig, f'indirect_{len(dispatchers)}')
        return f'{function}({index}{args})'

    body = CALL.sub(rewrite, body)
    if 'CALL_INDIRECT' in body or f'instance->{table}' in body or 'funcref_table_' in body:
        raise ValueError('Unsupported indirect call or dynamic table access')
    code = [dispatcher(name, signatures[sig], targets.get(sig, []))
            for sig, name in dispatchers.items()]
    return body, code
