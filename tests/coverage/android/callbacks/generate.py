"""Derive complete Android callback contracts and dispatch probes from the pin."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import run

HEADER = HERE.parents[3] / 'src/compiler/frontends/java/android_callbacks.h'
JAVA = dict(J='long', C='char', Z='boolean', I='int', B='byte', S='short', F='float', D='double',
            V='void', L='String', A='Object', Q='CharSequence')
TS = dict.fromkeys(JAVA, 'number') | dict(Z='boolean', V='void', L='string', A='unknown', Q='$JavaCharSequence')


def reference(t):
    return t.startswith(('Landroid/', 'Ljavax/', 'Lorg/'))


def reference_name(t):
    return t[1:-1].replace('/', '.').replace('$', '.')


def java_type(t):
    if reference(t):
        return reference_name(t).split('.')[-1]
    if t.startswith('['):
        return java_type(t[1:]) + '[]'
    return JAVA[t]


def storage(t):
    if reference(t):
        return '{$' + reference_name(t).replace('.', '_') + ':never}|null'
    if t.startswith('['):
        return '(' + storage(t[1:]) + ')[]' if reference(t[1:]) else TS[t[1:]] + '[]'
    return TS[t]


def references(methods):
    return sorted({t for _, _, args, result in methods for item in [*args, result] for t in [item.removeprefix('[')] if reference(t)})


def contracts(jar, *, shared=False):
    types = {}
    with zipfile.ZipFile(jar) as sdk:
        for entry in sorted(sdk.namelist()):
            if not entry.startswith(('android/', 'java/', 'javax/', 'org/')) or not entry.endswith('.class'):
                continue
            info = {}
            flags, owner, _, methods = run.parse_class(sdk.read(entry), entry, type_info=info)
            if 'binary_only' not in info:
                types[owner] = flags, info['bases'], methods
    # Cross-package arguments may already be listeners in the shared set.
    # Resolve those before selecting the framework references.
    common = select_contracts(types, shared=True)
    if shared:
        yield from common
    else:
        yield from select_contracts(types, shared=False, reserved={key for key, _ in common})


def select_contracts(types, *, shared, reserved=frozenset()):
    packages = ('javax/', 'org/') if shared else ('android/',)
    classes = {key: value for key, value in types.items() if key.startswith(packages)}
    # Keep existing opaque parameter types and listener identities stable.
    # Only invoke abstract members. A default body in the SDK can be a stub.
    candidates = signatures_for(classes, shared, abstract_only=False)
    # Retain opaque argument types selected by the original scalar and
    # primitive-array contracts. A framework type cannot also be emitted
    # as a listener without changing the existing structural type checks.
    scalar = {owner for owner, signatures in candidates.items()
              if all(not r.startswith('[') and r != 'J' and
                     all(t not in ('J', '[J') and not t.startswith('[L') for t in args)
                     for _, _, args, r in signatures)}
    opaque = {t[1:-1] for key in scalar for t in references(candidates[key])}
    for owner in opaque - scalar:
        candidates.pop(owner, None)
    selected = {}
    for owner, signatures in candidates.items():
        if eligible(owner, signatures, classes, candidates):
            selected[owner] = signatures

    # Give the original contracts priority. An opaque reference must never
    # acquire a listener definition, or vice versa, as the pool grows.
    opaque = {t[1:-1] for methods in selected.values() for t in references(methods)}
    # Process direct interfaces first, keeping previously selected types
    # stable when adding support for inherited contracts.
    pool = signatures_for(classes, shared, abstract_only=True, parents=types)
    for owner in sorted(pool, key=lambda key: len(classes[key][1]) > 1):
        signatures = pool[owner]
        if (owner in selected or owner in opaque or
                not eligible(owner, signatures, types, selected.keys() | reserved)):
            continue
        selected[owner] = signatures
        opaque.update(t[1:-1] for t in references(signatures))
    if any(t[1:-1] in selected for methods in selected.values() for t in references(methods)):
        raise ValueError('Listener type also used as an opaque reference')
    return sorted(selected.items())


def eligible(owner, signatures, classes, listeners):
    for descriptor in references(signatures):
        target = descriptor[1:-1]
        if target == owner or target in listeners or target not in classes or classes[target][0] & 0x4000:
            return False
    return True


def inherited_methods(bases, declared, parents):
    # Require an exact descriptor match for overrides. An unresolved base,
    # covariant return or overloaded method cannot silently drop obligations.
    known = {(name, desc) for _, name, desc in declared}
    seen = {'java/lang/Object'}
    pending = list(bases)
    inherited = []
    while pending:
        parent = pending.pop()
        if parent in seen:
            continue
        if parent not in parents:
            return None
        seen.add(parent)
        _, ancestors, members = parents[parent]
        pending.extend(ancestors)
        for access, name, desc in members:
            if access & 0x400 and not access & run.ACC_BRIDGE and (name, desc) not in known:
                inherited.append((access, name, desc))
                known.add((name, desc))
    return inherited


def signatures_for(classes, shared, *, abstract_only, parents=None):
    prefix = '(?:javax|org)' if shared else 'android'
    objects = 'L' + prefix + r'/[^;]+;|Ljava/lang/String;|'
    if abstract_only:
        objects += 'Ljava/lang/Object;|Ljava/lang/CharSequence;|'
    if abstract_only and not shared:
        objects += r'L(?:javax|org)/[^;]+;|'
    atom = '(?:' + objects + r'[CZIJBSDF])'
    token = r'\[?' + atom

    def compact(t):
        return (t.replace('Ljava/lang/String;', 'L').replace('Ljava/lang/Object;', 'A')
                .replace('Ljava/lang/CharSequence;', 'Q'))

    candidates = {}
    for owner, (flags, bases, methods) in classes.items():
        if abstract_only:
            methods = [m for m in methods if m[0] & 0x0400 and not m[0] & run.ACC_BRIDGE]
        if not flags & 0x200 or flags & 0x2000 or not methods:
            continue
        # Iterator<Entity> requires generic substitution. WindowManager's own
        # LayoutParams shadows the ViewGroup parameter in ViewManager.
        if owner in ('android/content/EntityIterator', 'android/view/WindowManager'):
            continue
        inherited = inherited_methods(bases, methods, parents or {})
        if inherited is None:
            continue
        methods = inherited + methods
        if len({name for _, name, _ in methods}) != len(methods):
            continue
        signatures = []
        for access, name, raw in methods:
            descriptor = raw.decode('ascii')
            args, result = descriptor[1:].split(')')
            if (access != 0x401 or not re.fullmatch('(?:' + token + ')*', args) or
                    not re.fullmatch(token + '|V', result)):
                break
            params = [compact(t) for t in re.findall(token, args)]
            # Inherited calls are extra assertions, never new inventory IDs.
            if len(signatures) < len(inherited):
                descriptor = None
            signatures.append((name.decode('ascii'), descriptor, params,
                               compact(result)))
        else:
            candidates[owner] = signatures
    return candidates


def header(interfaces, digest):
    lines = ['/* Generated by tests/coverage/android/callbacks/generate.py.',
             f' * Android SDK SHA-256 {digest} */',
             'static const struct { const char *name, *members; } android_callbacks[] = {']
    for owner, methods in interfaces:
        parts = []
        for name, _, args, result in methods:
            params = ','.join(f'p{i}:{storage(t)}' for i, t in enumerate(args))
            parts.append(f'{name}({params}):{storage(result)};')
        canonical = owner.replace('/', '.').replace('$', '.')
        lines.append('{' + json.dumps(canonical) + ',' + json.dumps(''.join(parts)) + '},')
    lines.extend(['};', 'static const struct { const char *name, *storage; } android_callback_refs[] = {'])
    for t in sorted({t for _, methods in interfaces for t in references(methods)}):
        lines.append('{' + json.dumps(reference_name(t)) + ',' + json.dumps(storage(t)) + '},')
    lines.append('};')
    return subprocess.check_output(['clang-format', '--assume-filename=' + str(HEADER)],
                                   input='\n'.join(lines) + '\n', text=True)


def literal(t, i):
    if reference(t):
        return 'null'
    if t.startswith('['):
        return 'new ' + java_type(t) + '{' + literal(t[1:], i) + ', ' + literal(t[1:], i+1) + '}'
    if t in ('A', 'Q'):
        return f'"text{i}"'
    if t == 'J':
        return f'{(4294967296+i)*(1 if i%2 else -1)}L'
    return {'C': f'(char){65+i}', 'B': f'(byte){i}', 'S': f'(short){i}', 'I': str(i), 'F': f'{i}.5f',
            'D': f'{i}.25', 'Z': 'true' if i % 2 else 'false', 'L': f'"arg{i}"'}[t]


def probe(batch, index, prefix):
    imports, names, members, calls, ids = [], [], [], [], []
    cls = f'{prefix}Callbacks{index}'
    for owner, methods in batch:
        canonical = owner.replace('/', '.').replace('$', '.')
        simple = canonical.split('.')[-1]
        for t in references(methods):
            line = f'import {reference_name(t)};'
            if line not in imports:
                imports.append(line)
        names.append(simple)
        imports.append(f'import {canonical};')
        target = f'listener{len(names)}'
        calls.append(f'{simple} {target} = instance;')
        inherited = any(descriptor is None for _, descriptor, _, _ in methods)
        guard = f'inherited{len(names)}'
        if inherited:
            calls.append(f'boolean {guard} = true;')
        for name, descriptor, args, result in methods:
            if descriptor is not None:
                ids.append(f'{owner}#{name}{descriptor}')
            n = len(members) + 1
            values = [literal(t, i+1) for i, t in enumerate(args)]
            params = ', '.join(f'{java_type(t)} a{i}' for i, t in enumerate(args))
            checks = []
            for i, t in enumerate(args):
                if t in ('[L', '[A', '[Q'):
                    checks.extend([f'a{i}.length == 2', f'{literal(t[1:], i+1)}.equals(a{i}[0])',
                                   f'{literal(t[1:], i+2)}.equals(a{i}[1])'])
                elif t.startswith('['):
                    checks.extend([f'a{i}.length == 2', f'a{i}[0] == {literal(t[1:], i+1)}',
                                   f'a{i}[1] == {literal(t[1:], i+2)}'])
                elif t in ('L', 'A', 'Q'):
                    checks.append(f'{values[i]}.equals(a{i})')
                else:
                    checks.append(f'a{i} == {values[i]}')
            check = ' && '.join(checks) or 'true'
            # LocationListener also has a default List<Location> overload.
            # A typed argument makes javac choose the single-location contract.
            if owner == 'android/location/LocationListener' and name == 'onLocationChanged':
                calls.append(f'Location location{n} = null;')
                values[0] = f'location{n}'
            invoke = f'{target}.{name}({", ".join(values)})'
            body = f'hit = ({check}) ? {n} : -1;'
            if result != 'V':
                value = literal(result, 7)
                body += f' return {value};'
                verify = f'{value}.equals({invoke})' if result in ('L', 'A', 'Q') else f'{invoke} == {value}'
                if result.startswith('['):
                    calls.append(f'{java_type(result)} returned{n} = {invoke};')
                    verify = f'returned{n}.length == 2'
                    for j in (0, 1):
                        element = literal(result[1:], 7+j)
                        item = f'returned{n}[{j}]'
                        verify += ' && ' + (f'{element}.equals({item})' if result in ('[L', '[A', '[Q') else f'{item} == {element}')
                verify = f'{verify} && instance.hit == {n}'
            else:
                calls.append(f'{invoke};')
                verify = f'instance.hit == {n}'
            if descriptor is None:
                calls.append(f'{guard} = {verify} && {guard};')
            else:
                if inherited:
                    verify += f' && {guard}'
                calls.append(f'System.out.println({verify});')
            members.append(f'public {java_type(result)} {name}({params}) {{ {body} }}')
    source = '\n'.join(imports + [f'public class {cls} implements {", ".join(names)} {{',
                        'int hit;', *members, f'public static void main(String[] args) throws Exception {{',
                        f'{cls} instance = new {cls}();', *calls, '}', '}', ''])
    return dict(name=cls, ids=ids, source=source)


def batches(interfaces, prefix=''):
    groups = []
    for owner, methods in interfaces:
        keys = {owner.replace('$', '/').split('/')[-1], *(m[0] for m in methods)}
        refs = {java_type(t): t for t in references(methods)}
        if len(refs) != len(references(methods)) or keys.intersection(refs):
            raise ValueError('Ambiguous imports in ' + owner)
        # Inherited member types take precedence over imports inside the class.
        # Keep DialogInterface.OnCancelListener out of unrelated listener probes.
        isolated = 'android/content/DialogInterface'
        for seen, imported, batch in groups:
            if (not seen.intersection(keys | refs.keys()) and not keys.intersection(imported) and
                    all(imported.get(key, t) == t for key, t in refs.items()) and len(batch) < 24 and
                    owner != isolated and batch[0][0] != isolated):
                break
        else:
            seen, imported, batch = set(), {}, []
            groups.append((seen, imported, batch))
        imported.update(refs)
        seen.update(keys)
        batch.append((owner, methods))
    return [probe(batch, i, prefix) for i, (_, _, batch) in enumerate(groups)]


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--write', action='store_true')
    parser.add_argument('--probes', action='store_true')
    scope = parser.add_mutually_exclusive_group()
    scope.add_argument('--bluetooth', action='store_true')
    scope.add_argument('--shared', action='store_true')
    scope.add_argument('--all', action='store_true')
    args = parser.parse_args()
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    if run.sha256_of(jar) != pin['sha256']:
        sys.exit('Android SDK digest mismatch')
    interfaces = list(contracts(jar))
    shared = list(contracts(jar, shared=True))
    text = header(interfaces + shared, pin['sha256'])
    if args.write:
        HEADER.write_text(text)
    elif HEADER.read_text() != text:
        sys.exit('Regenerate android_callbacks.h')
    if args.bluetooth:
        interfaces = [(name, methods) for name, methods in interfaces
                      if name.startswith('android/bluetooth/')]
    if args.shared:
        interfaces = []
    if not (args.shared or args.all):
        shared = []
    if args.probes:
        probes = batches(interfaces) + batches(shared, 'Shared')
        print(json.dumps(dict(jar=str(jar), sha256=pin['sha256'], probes=probes)))
    else:
        interfaces += shared
        print(len(interfaces), 'interfaces,', sum(desc is not None for _, m in interfaces for _, desc, _, _ in m), 'methods')
