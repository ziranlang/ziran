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

sys.path.insert(0, str(HERE.parent / 'java-types'))
import java_types
from functions import EXTRA

HEADER = HERE.parents[3] / 'src/compiler/frontends/java/android_callbacks.h'
FUNCTIONS = {
    'Ljava/lang/Runnable;': 'run():void;',
    'Ljava/util/function/Consumer;': 'accept(value:unknown):void;',
}
JAVA = dict(J='long', C='char', Z='boolean', I='int', B='byte', S='short', F='float', D='double',
            V='void', L='String', A='Object', Q='CharSequence')
TS = dict.fromkeys(JAVA, 'number') | dict(Z='boolean', V='void', L='string', A='unknown', Q='$JavaCharSequence')


def reference(t):
    return t.startswith(('Landroid/', 'Ljavax/', 'Lorg/', 'Ljava/'))


def reference_name(t):
    return t[1:-1].replace('/', '.').replace('$', '.')


def java_type(t):
    if reference(t):
        return reference_name(t).split('.')[-1]
    if t.startswith('['):
        return java_type(t[1:]) + '[]'
    return JAVA[t]


def storage(t):
    # App implementations of these interfaces can be called by the receiver.
    if t in FUNCTIONS:
        return '{' + FUNCTIONS[t] + '}|null'
    if reference(t):
        return '{$' + reference_name(t).replace('.', '_') + ':never}|null'
    if t.startswith('['):
        return '(' + storage(t[1:]) + ')[]' if reference(t[1:]) else TS[t[1:]] + '[]'
    return TS[t]


def references(methods):
    return sorted({t for _, _, args, result in methods for item in [*args, result] for t in [item.removeprefix('[')] if reference(t)})


def read_types(jar):
    types = {}
    with zipfile.ZipFile(jar) as sdk:
        for entry in sorted(sdk.namelist()):
            if not entry.startswith(('android/', 'java/', 'javax/', 'org/')) or not entry.endswith('.class'):
                continue
            info = {}
            flags, owner, _, methods = run.parse_class(sdk.read(entry), entry, type_info=info)
            if 'binary_only' not in info:
                types[owner] = flags, info['bases'], methods
    return types


def interface_sets(types):
    # Cross-package arguments may already be listeners in the shared set.
    # Resolve those before selecting the framework references.
    common = select_contracts(types, shared=True)
    framework = select_contracts(types, shared=False, reserved={key for key, _ in common})
    framework, shared = extend_contracts(types, framework, common)
    return framework, shared, java_contracts(types, framework + shared)


def contracts(jar, *, shared=False):
    yield from interface_sets(read_types(jar))[shared]


def java_dependencies(interfaces, types):
    # Include parameter, return and parent types so the loader can link
    # interfaces introduced after the host JDK, including nested classes.
    owners = {owner for owner, _ in interfaces}
    pending = list(owners)
    for _, methods in interfaces:
        pending.extend(t[1:-1] for t in references(methods))
    patch = set()
    while pending:
        key = pending.pop()
        if key in patch or not java_types.module_for(key):
            continue
        patch.add(key)
        pending.extend(types[key][1])
        if '$' in key:
            pending.append(key.rpartition('$')[0])
    if not owners <= patch:
        raise ValueError('Cannot patch Java callback interface')
    return patch


def java_contracts(types, existing):
    # The function probe exercises its own interfaces with live lambdas.
    # Dispatch here requires the actual SDK class in a patched JVM module.
    classes = {key: value for key, value in types.items()
               if key.startswith('java/') and key not in EXTRA
               and not key.startswith('java/util/function/')
               and java_types.module_for(key)}
    pool = signatures_for(classes, True, abstract_only=True, parents=types, java=True)
    listeners = {key for key, _ in existing}
    opaque = {t[1:-1] for _, methods in existing for t in references(methods)}
    selected = []
    for owner, methods in sorted(pool.items()):
        if owner in opaque or not eligible(owner, methods, types, listeners):
            continue
        # PrimitiveIterator specializations need generic substitution. Avoid
        # Object overrides and function arguments with erased type parameters.
        refs = references(methods)
        if (owner.startswith('java/util/PrimitiveIterator$') or
                any(t.startswith('Ljava/util/function/') for t in refs) or
                any(name in ('equals', 'toString', 'hashCode') or
                    (FUNCTIONS.keys() & set(args) and result != 'V')
                    for name, _, args, result in methods)):
            continue
        selected.append((owner, methods))
        listeners.add(owner)
        opaque.update(t[1:-1] for t in refs)
    return selected


def extend_contracts(types, framework, common):
    # Java reference types can make a previously opaque SDK type a listener.
    # Keep the established roles across both packages before adding contracts.
    listeners = {key for key, _ in framework + common}
    opaque = {t[1:-1] for _, methods in framework + common for t in references(methods)}
    groups = []
    for shared, initial in enumerate((framework, common)):
        packages = ('javax/', 'org/') if shared else ('android/',)
        classes = {key: value for key, value in types.items() if key.startswith(packages)}
        pool = signatures_for(classes, shared, abstract_only=True, parents=types, java=True)
        selected = list(initial)
        for owner, methods in sorted(pool.items()):
            if owner in listeners or owner in opaque or not eligible(owner, methods, types, listeners):
                continue
            refs = references(methods)
            if not any(t.startswith('Ljava/') for t in refs):
                continue
            selected.append((owner, methods))
            listeners.add(owner)
            opaque.update(t[1:-1] for t in refs)
        groups.append(sorted(selected))
    return groups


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


def signatures_for(classes, shared, *, abstract_only, parents=None, java=False):
    prefix = '(?:javax|org)' if shared else 'android'
    objects = 'L' + prefix + r'/[^;]+;|Ljava/lang/String;|'
    if abstract_only:
        objects += 'Ljava/lang/Object;|Ljava/lang/CharSequence;|'
    if java:
        objects += r'Ljava/[^;]+;|'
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
    for t, method in FUNCTIONS.items():
        lines.append('{' + json.dumps(reference_name(t)) + ',' + json.dumps(method) + '},')
    lines.extend(['};', 'static const struct { const char *name, *storage; } android_callback_refs[] = {'])
    for t in sorted({t for _, methods in interfaces for t in references(methods)}):
        if t in FUNCTIONS:
            continue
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
    helpers = set()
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
            checks, actions = [], []
            for i, t in enumerate(args):
                if t in FUNCTIONS:
                    actions.append(i)
                elif t in ('[L', '[A', '[Q'):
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
            if actions and result != 'V':
                raise ValueError('Untested action return shape in ' + owner)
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
                if actions:
                    # The null dispatch must leave the counter untouched. Then
                    # pass the implementing class and check each invocation.
                    calls.extend([f'boolean empty{n} = {verify} && instance.runs == 0;',
                                  'instance.hit = 0;'])
                    for i in actions:
                        helpers.add(java_type(args[i]))
                        values[i] = 'instance'
                        op = 'run()' if args[i] == 'Ljava/lang/Runnable;' else 'accept(null)'
                        body += f' if (a{i} != null) {{ a{i}.{op}; }}'
                    calls.append(f'{target}.{name}({", ".join(values)});')
                    verify += f' && empty{n} && instance.runs == {len(actions)}'
            if descriptor is None:
                calls.append(f'{guard} = {verify} && {guard};')
            else:
                if inherited:
                    verify += f' && {guard}'
                calls.append(f'System.out.println({verify});')
            if actions:
                calls.append('instance.runs = 0;')
            members.append(f'public {java_type(result)} {name}({params}) {{ {body} }}')
    if helpers:
        names.extend(sorted(helpers))
        members.append('int runs;')
        if 'Runnable' in helpers:
            members.append('public void run() { runs += 1; }')
        if 'Consumer' in helpers:
            members.append('public void accept(Object value) { runs += value == null ? 1 : -1; }')
    # InvocationHandler.invoke can propagate Throwable through its interface.
    throws = 'Throwable' if prefix == 'Java' else 'Exception'
    source = '\n'.join(imports + [f'public class {cls} implements {", ".join(names)} {{',
                        'int hit;', *members, f'public static void main(String[] args) throws {throws} {{',
                        f'{cls} instance = new {cls}();', *calls, '}', '}', ''])
    return dict(name=cls, ids=ids, source=source)


def action_names(imports):
    # The app class also implements the live arguments. Keep listeners
    # declaring their own run or accept methods in separate batches.
    return {FUNCTIONS[t].partition('(')[0] for t in imports.values() if t in FUNCTIONS}


def member_names(owner, types):
    # Two unrelated default implementations can conflict even when neither
    # is exercised. Reserve all inherited instance names in the app class.
    pending, seen = [owner], set()
    while pending:
        key = pending.pop()
        if key in seen or key == 'java/lang/Object':
            continue
        seen.add(key)
        _, bases, members = types[key]
        pending.extend(bases)
        for flags, name, _ in members:
            if flags & 1 and not flags & 8:
                yield name.decode('ascii')


def batches(interfaces, prefix='', *, types=None):
    groups = []
    for owner, methods in interfaces:
        keys = {owner.replace('$', '/').split('/')[-1], *(m[0] for m in methods)}
        if types is not None:
            keys.update(member_names(owner, types))
        refs = {java_type(t): t for t in references(methods)}
        if len(refs) != len(references(methods)) or keys.intersection(refs.keys() | action_names(refs)):
            raise ValueError('Ambiguous imports in ' + owner)
        # Inherited member types take precedence over imports inside the class.
        # Keep DialogInterface.OnCancelListener out of unrelated listener probes.
        isolated = 'android/content/DialogInterface'
        for seen, imported, batch in groups:
            if (not seen.intersection(keys | refs.keys() | action_names(refs)) and
                    not keys.intersection(imported.keys() | action_names(imported)) and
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
    scope.add_argument('--java', action='store_true')
    parser.add_argument('--include-java', action='store_true')
    parser.add_argument('--java-modules', type=Path)
    args = parser.parse_args()
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    if run.sha256_of(jar) != pin['sha256']:
        sys.exit('Android SDK digest mismatch')
    types = read_types(jar)
    interfaces, shared, java = interface_sets(types)
    text = header(interfaces + shared + java, pin['sha256'])
    if args.write:
        HEADER.write_text(text)
    elif HEADER.read_text() != text:
        sys.exit('Regenerate android_callbacks.h')
    if args.bluetooth:
        interfaces = [(name, methods) for name, methods in interfaces
                      if name.startswith('android/bluetooth/')]
    if not (args.java or args.include_java):
        java = []
    if args.shared or args.java:
        interfaces = []
    if not (args.shared or args.all):
        shared = []
    if args.probes:
        probes = batches(interfaces) + batches(shared, 'Shared')
        probes += batches(java, 'Java', types=types)
        modules = {}
        if java and args.java_modules:
            # Keep this patch separate from the full type probe. Loading every
            # SDK class here makes JVM startup dominate small callback batches.
            sdk, rows = java_types.prepare(args.java_modules, java_dependencies(java, types))
            if sdk != jar:
                raise ValueError('Different Java callback reference')
            modules = {row['id']: row['module'] for row in rows}
        print(json.dumps(dict(jar=str(jar), sha256=pin['sha256'], probes=probes, modules=modules)))
    else:
        interfaces += shared + java
        print(len(interfaces), 'interfaces,', sum(desc is not None for _, m in interfaces for _, desc, _, _ in m), 'methods')
