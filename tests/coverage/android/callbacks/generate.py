"""Derive complete Android callback contracts and dispatch probes from the pin."""
import argparse
from collections import Counter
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
    'Ljava/util/concurrent/Callable;': 'call():unknown;',
    'Ljava/util/function/Consumer;': 'accept(value:unknown):void;',
    'Ljava/util/function/IntFunction;': 'apply(value:number):unknown;',
}
# Exercise singleton identity at the callback boundary. Dispatch receives
# credit only for the declared method, never for the enum or its fields.
ENUM_VALUES = {
    'Landroid/text/Layout$Alignment;': 'ALIGN_CENTER',
    'Ljava/nio/file/FileVisitResult;': 'SKIP_SUBTREE',
    'Ljava/nio/file/LinkOption;': 'NOFOLLOW_LINKS',
    'Ljava/sql/RowIdLifetime;': 'ROWID_VALID_TRANSACTION',
    'Ljava/util/concurrent/TimeUnit;': 'MICROSECONDS',
}
JAVA = dict(J='long', C='char', Z='boolean', I='int', B='byte', S='short', F='float', D='double',
            V='void', L='String', A='Object', Q='CharSequence')
TS = dict.fromkeys(JAVA, 'number') | dict(Z='boolean', V='void', L='string', A='unknown', Q='$JavaCharSequence')

# Boot interfaces the JVM loads before any application classpath.
BOOT_OWNERS = ('java/lang/reflect/AnnotatedElement java/nio/file/Path java/util/Collection java/util/Iterator '
               'java/util/List java/util/Map java/util/Set java/util/Spliterator').split()
XML_OWNERS = ['javax/xml/' + name for name in (
    'datatype/DatatypeFactory datatype/Duration datatype/XMLGregorianCalendar '
    'parsers/DocumentBuilder parsers/SAXParser transform/Transformer transform/TransformerFactory '
    'transform/sax/SAXTransformerFactory validation/Schema validation/SchemaFactory '
    'validation/SchemaFactoryLoader validation/TypeInfoProvider validation/Validator '
    'validation/ValidatorHandler xpath/XPathFactory').split()]


FRAMEWORK_OWNERS = ['android/' + owner for owner in (
    'content/Context content/pm/PackageManager webkit/WebSettings app/FragmentTransaction '
    'net/http/BidirectionalStream webkit/CookieManager net/http/UrlResponseInfo '
    'webkit/ServiceWorkerWebSettings webkit/WebViewDatabase webkit/ClientCertRequest '
    'app/job/JobScheduler net/http/UploadDataSink text/SegmentFinder webkit/PermissionRequest '
    'hardware/BatteryState speech/tts/UtteranceProgressListener text/ClipboardManager '
    'transition/TransitionPropagation webkit/SafeBrowsingResponse webkit/TracingController '
    'app/FragmentContainer net/http/HeaderBlock').split()]


def reference(t):
    return t.startswith(('Landroid/', 'Ljavax/', 'Lorg/', 'Ljava/'))


def reference_name(t):
    return t[1:-1].replace('/', '.').replace('$', '.')


def java_type(t, *, qualified=False):
    if reference(t):
        return reference_name(t) if qualified else reference_name(t).split('.')[-1]
    if t.startswith('['):
        return java_type(t[1:], qualified=qualified) + '[]'
    return JAVA[t]


def enum_marker(t):
    return '$' + reference_name(t).replace('.', '_')


def storage(t):
    # App implementations of these interfaces can be called by the receiver.
    if t in FUNCTIONS:
        return '{' + FUNCTIONS[t] + '}|null'
    if t in ENUM_VALUES:
        return '{' + enum_marker(t) + '():void;name():string;ordinal():number;}|null'
    if t == 'Ljava/util/regex/Matcher;':
        return '$Matcher|null'
    if t in ('Landroid/graphics/Rect;', 'Landroid/graphics/Point;', 'Landroid/graphics/Insets;'):
        return '$Graphics' + java_type(t) + '|null'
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
    # Each receiver implements the full abstract contract, including inherited
    # obligations. A referenced interface can itself have a dispatch probe.
    result = []
    for prefix in ('android/', ('javax/', 'org/'), 'java/'):
        classes = {key: value for key, value in types.items() if key.startswith(prefix)}
        pool = signatures_for(classes, prefix != 'android/', parents=types)
        selected = []
        for owner, methods in sorted(pool.items()):
            if prefix == 'java/':
                # The patch must have a matching JVM module. Lambda probes own
                # the function IDs. PrimitiveIterator requires substitution.
                if (not java_types.module_for(owner) or owner in EXTRA or
                        owner.startswith(('java/util/function/', 'java/util/PrimitiveIterator$')) or
                        any(name in ('equals', 'toString', 'hashCode') for name, _, _, _ in methods)):
                    continue
            # Window.Callback also takes ActionMode.Callback. Both would
            # introduce the same simple name through a single-type import.
            if owner == 'android/view/Window$Callback':
                continue
            if owner == 'java/util/concurrent/Delayed':
                # Comparable<Delayed> narrows the inherited Object argument.
                methods = [(name, desc, ['Ljava/util/concurrent/Delayed;']
                            if name == 'compareTo' and desc is None else args, result)
                           for name, desc, args, result in methods]
            refs = references(methods)
            if any(t[1:-1] not in types or (types[t[1:-1]][0] & 0x4000 and t not in ENUM_VALUES) or
                   (t.startswith('Ljava/util/function/') and t not in FUNCTIONS) for t in refs):
                continue
            selected.append((owner, methods))
        result.append(selected)
    return result


def contracts(jar, *, shared=False):
    yield from interface_sets(read_types(jar))[shared]


def boot_sets(types):
    selected = {owner: types[owner] for owner in BOOT_OWNERS}
    signatures = signatures_for(selected, True, parents=types, expanded=True)
    if set(signatures) != set(BOOT_OWNERS):
        raise ValueError('Missing boot dispatch contract')
    return [(owner, signatures[owner]) for owner in BOOT_OWNERS]


def xml_sets(types):
    selected = {owner: types[owner] for owner in XML_OWNERS}
    signatures = signatures_for(selected, True, parents=types, expanded=True,
                               abstract_classes=True)
    if set(signatures) != set(XML_OWNERS):
        raise ValueError('Missing XML dispatch contract')
    return [(owner, signatures[owner]) for owner in XML_OWNERS]


def framework_sets(types):
    selected = {owner: types[owner] for owner in FRAMEWORK_OWNERS}
    signatures = signatures_for(selected, False, parents=types, expanded=True, abstract_classes=True)
    for owner, (_, parents, table) in selected.items():
        if parents != ['java/lang/Object'] or not any(a & 5 and n == b'<init>' and d == b'()V'
                                                     for a, n, d in table):
            raise ValueError('Expected standalone Android class ' + owner)
    return [(owner, signatures[owner]) for owner in FRAMEWORK_OWNERS]


ITERABLE = 'java/lang/Iterable'


def specialize(owner, method):
    name, descriptor, args, result = method
    if descriptor is None:
        if owner in ('java/util/stream/DoubleStream', 'java/util/stream/IntStream',
                     'java/util/stream/LongStream') and result == 'Ljava/util/stream/BaseStream;':
            result = 'L' + owner + ';'
    return name, descriptor, args, result


def additional_sets(types):
    current = {key for group in interface_sets(types) for key, _ in group}
    for prefix, packages in [('Android', 'android/'), ('Shared', ('org/', 'javax/')), ('Java', 'java/')]:
        candidates = {k: t for k, t in types.items() if k.startswith(packages) and k not in current
                      and k not in EXTRA and not k.startswith('java/util/function/')}
        signatures = signatures_for(candidates, prefix != 'Android', parents=types, expanded=True)
        selected = []
        for owner, methods in sorted(signatures.items()):
            if prefix == 'Java' and not java_types.module_for(owner):
                continue
            # Raw chrono interfaces erase Comparable's parameter to Object.
            if owner in ('java/time/chrono/ChronoLocalDateTime', 'java/time/chrono/ChronoZonedDateTime'):
                methods = [('compareTo', None, ['A'], 'I'), *methods]
            selected.append((owner, [specialize(owner, m) for m in methods]))
        yield prefix, selected
        if prefix == 'Java':
            yield 'Iterable', [(ITERABLE, signatures[ITERABLE])]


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


def inherited_methods(bases, declared, parents, *, bridges):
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
            if access & run.ACC_BRIDGE:
                bridges.add((name, desc))
            if access & 0x400 and not access & run.ACC_BRIDGE and (name, desc) not in known:
                inherited.append((access, name, desc))
                known.add((name, desc))
    return inherited


def typed_overloads(methods):
    # Preserve the original timed groups. Mixed and array signatures use
    # the separate dispatch reference with fully qualified types.
    shapes = Counter((name, len(args)) for name, _, args, _ in methods)
    typed = {name for (name, _), count in shapes.items() if count > 1}
    seen = set()
    for name, _, args, _ in methods:
        if name not in typed:
            continue
        if len(args) != 1 or args[0].startswith('['):
            return None
        key = name, java_type(args[0])
        if key in seen:
            return None
        seen.add(key)
    return typed


def signatures_for(classes, shared, *, parents, expanded=False, abstract_classes=False):
    packages = 'javax|org|java' if shared else 'android|javax|org|java'
    objects = r'L(?:' + packages + r')/[^;]+;|'
    atom = '(?:' + objects + r'[CZIJBSDF])'
    token = r'\[?' + atom

    def compact(t):
        return (t.replace('Ljava/lang/String;', 'L').replace('Ljava/lang/Object;', 'A')
                .replace('Ljava/lang/CharSequence;', 'Q'))

    # Abstract public methods, with varargs represented by their array type.
    allowed = {0x401, 0x481}
    candidates = {}
    for owner, (flags, bases, methods) in classes.items():
        bridges = {(name, desc) for access, name, desc in methods if access & run.ACC_BRIDGE}
        methods = [m for m in methods if m[0] & 0x0400 and not m[0] & run.ACC_BRIDGE]
        if abstract_classes:
            if flags & 0x200 or not flags & 0x400 or not methods:
                continue
        elif not flags & 0x200 or flags & 0x2000 or not methods:
            continue
        # WindowManager's own LayoutParams shadows the ViewGroup parameter in ViewManager.
        if not expanded and owner == 'android/view/WindowManager':
            continue
        inherited = inherited_methods(bases, methods, parents, bridges=bridges)
        if inherited is None:
            continue
        # A javac bridge already supplies the original descriptor when a
        # derived interface narrows a return type. Only emit the override.
        inherited = [m for m in inherited if m[1:] not in bridges]
        methods = inherited + methods
        signatures = []
        for access, name, raw in methods:
            descriptor = raw.decode('ascii')
            args, result = descriptor[1:].split(')')
            if (access not in allowed or not re.fullmatch('(?:' + token + ')*', args) or
                    not re.fullmatch(token + '|V', result)):
                break
            params = [compact(t) for t in re.findall(token, args)]
            # Inherited calls are extra assertions, never new inventory IDs.
            if len(signatures) < len(inherited):
                descriptor = None
                # EntityIterator inherits Iterator<Entity>. Its erased next()
                # requires a covariant implementation and a javac bridge.
                if owner == 'android/content/EntityIterator' and name == b'next' and raw == b'()Ljava/lang/Object;':
                    result = 'Landroid/content/Entity;'
            signatures.append((name.decode('ascii'), descriptor, params,
                               compact(result)))
        else:
            # Keep unsupported contracts intact for JVM-only verification.
            if expanded or typed_overloads(signatures) is not None:
                candidates[owner] = signatures
    return candidates


def header(interfaces, digest, classes=()):
    # Emit named contracts for listeners that also appear as parameters or
    # return values. The dependency list includes cycles (DOM Node/Document)
    # and is independent of import order and simple-name collisions.
    kinds = [(owner, methods, 0) for owner, methods in interfaces]
    kinds += [(owner, methods, 1) for owner, methods in classes]
    indices = {'L' + owner + ';': i for i, (owner, _, _) in enumerate(kinds)}
    refs = {t for _, methods, _ in kinds for t in references(methods)}
    symbols = {t: '$sdk_' + reference_name(t).replace('.', '_') for t in refs & indices.keys()}
    if len(set(symbols.values())) != len(symbols):
        raise ValueError('Duplicate Android callback type symbol')

    def member_type(t):
        if t in symbols:
            return symbols[t] + '|null'
        if t.startswith('[') and t[1:] in symbols:
            return '(' + member_type(t[1:]) + ')[]'
        return storage(t)

    lines = ['/* Generated by tests/coverage/android/callbacks/generate.py.',
             f' * Android SDK SHA-256 {digest} */',
             'static const struct { const char *name, *members, *symbol; unsigned begin, end; int kind; } android_callbacks[] = {']
    edges, overloads = [], []
    for owner, methods, kind in kinds:
        parts = []
        names = Counter(name for name, _, _, _ in methods)
        shapes = Counter((name, len(args)) for name, _, args, _ in methods)
        slots = set()
        for name, _, args, result in methods:
            params = ','.join(f'p{i}:{member_type(t)}' + ('|null' if t.startswith('[') and reference(t[1:]) else '')
                              for i, t in enumerate(args))
            if names[name] > 1:
                # Distinct arities need no type selection. Equal arities use
                # the complete static Java signature, including array rank.
                parameter = ''
                if shapes[name, len(args)] > 1:
                    parameter = ','.join(java_type(t, qualified=True) for t in args)
                overloads.append([indices['L' + owner + ';'], name, java_type(result), len(args), parameter])
                suffix = parameter.replace('.', '$').replace(',', '$$').replace('[]', '$array')
                name += '$$' + (suffix or f'arity{len(args)}')
            if name in slots:
                raise ValueError(f'Duplicate dispatch slot {owner}.{name}')
            slots.add(name)
            parts.append(('abstract ' if kind else '') + f'{name}({params}):{member_type(result)};')
        canonical = owner.replace('/', '.').replace('$', '.')
        symbol = symbols.get('L' + owner + ';', '')
        begin = len(edges)
        edges.extend(indices[t] for t in references(methods) if t in symbols)
        fields = [canonical, ''.join(parts), symbol, begin, len(edges), kind]
        lines.append('{' + ','.join(map(json.dumps, fields)) + '},')
    for t, method in FUNCTIONS.items():
        lines.append('{' + json.dumps(reference_name(t)) + ',' + json.dumps(method) + ',"",0,0,0},')
    lines.extend(['};', 'static const unsigned android_callback_edges[] = {',
                  ','.join(map(str, edges)) or '0', '};',
                  'static const struct { unsigned owner; const char *name, *result; int arity; const char *parameter; } android_overloads[] = {'])
    for row in overloads:
        lines.append('{' + ','.join(map(json.dumps, row)) + '},')
    lines.extend(['};', 'static const struct { const char *name, *storage; } android_callback_refs[] = {'])
    for t in sorted(refs - symbols.keys() - FUNCTIONS.keys()):
        lines.append('{' + json.dumps(reference_name(t)) + ',' + json.dumps(storage(t)) + '},')
    lines.append('};')
    lines.append('static const struct { const char *owner, *marker; } android_callback_enums[] = {')
    for t in sorted(ENUM_VALUES):
        lines.append('{' + json.dumps(reference_name(t)) + ',' + json.dumps(enum_marker(t)) + '},')
    lines.append('};')
    return subprocess.check_output(['clang-format', '--assume-filename=' + str(HEADER)],
                                   input='\n'.join(lines) + '\n', text=True)


def literal(t, i, *, qualified=False):
    if t in ENUM_VALUES:
        return java_type(t, qualified=qualified) + '.' + ENUM_VALUES[t]
    if reference(t):
        return 'null'
    if t.startswith('['):
        elements = [literal(t[1:], n, qualified=qualified) for n in (i, i+1)]
        return 'new ' + java_type(t, qualified=qualified) + '{' + ', '.join(elements) + '}'
    if t in ('A', 'Q'):
        return f'"text{i}"'
    if t == 'J':
        return f'{(4294967296+i)*(1 if i%2 else -1)}L'
    return {'C': f'(char){65+i}', 'B': f'(byte){i}', 'S': f'(short){i}', 'I': str(i), 'F': f'{i}.5f',
            'D': f'{i}.25', 'Z': 'true' if i % 2 else 'false', 'L': f'"arg{i}"'}[t]


def probe(batch, index, prefix, *, qualified=False, subclass=False):
    def spelling(t):
        return java_type(t, qualified=qualified)

    imports, names, members, calls, ids = [], [], [], [], []
    helpers = set()
    cls = f'{prefix}Callbacks{index}'
    for owner, methods in batch:
        canonical = owner.replace('/', '.').replace('$', '.')
        simple = canonical if qualified else canonical.split('.')[-1]
        if not qualified:
            for dependency in [*(reference_name(t) for t in references(methods)), canonical]:
                line = f'import {dependency};'
                if line not in imports:
                    imports.append(line)
        names.append(simple)
        shapes = Counter((name, len(args)) for name, _, args, _ in methods)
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
            values = [literal(t, i+1, qualified=qualified) for i, t in enumerate(args)]
            params = ', '.join(f'{spelling(t)} a{i}' for i, t in enumerate(args))
            checks, actions = [], []
            for i, t in enumerate(args):
                if t in FUNCTIONS:
                    actions.append(i)
                elif t in ('[L', '[A', '[Q'):
                    checks.extend([f'a{i}.length == 2', f'{literal(t[1:], i+1)}.equals(a{i}[0])',
                                   f'{literal(t[1:], i+2)}.equals(a{i}[1])'])
                elif t.startswith('['):
                    checks.extend([f'a{i}.length == 2', f'a{i}[0] == {literal(t[1:], i+1, qualified=qualified)}',
                                   f'a{i}[1] == {literal(t[1:], i+2, qualified=qualified)}'])
                elif t in ('L', 'A', 'Q'):
                    checks.append(f'{values[i]}.equals(a{i})')
                else:
                    checks.append(f'a{i} == {values[i]}')
            check = ' && '.join(checks) or 'true'
            # Explicit static types disambiguate nulls and distinguish a
            # String passed as Object from the String overload itself. A subclass
            # may also inherit concrete overloads absent from this method list.
            if subclass or shapes[name, len(args)] > 1:
                for i, t in enumerate(args):
                    local = f'argument{n}_{i}'
                    calls.append(f'{spelling(t)} {local} = {values[i]};')
                    values[i] = local
            # LocationListener also has a default List<Location> overload.
            # A typed argument makes javac choose the single-location contract.
            if owner == 'android/location/LocationListener' and name == 'onLocationChanged':
                calls.append(f'Location location{n} = null;')
                values[0] = f'location{n}'
            invoke = f'{target}.{name}({", ".join(values)})'
            body = f'hit = ({check}) ? {n} : -1;'
            if result != 'V':
                value = literal(result, 7, qualified=qualified)
                verify = f'{value}.equals({invoke})' if result in ('L', 'A', 'Q') else f'{invoke} == {value}'
                if result.startswith('['):
                    calls.append(f'{spelling(result)} returned{n} = {invoke};')
                    verify = f'returned{n}.length == 2'
                    for j in (0, 1):
                        element = literal(result[1:], 7+j, qualified=qualified)
                        item = f'returned{n}[{j}]'
                        verify += ' && ' + (f'{element}.equals({item})' if result in ('[L', '[A', '[Q') else f'{item} == {element}')
                verify = f'{verify} && instance.hit == {n}'
            else:
                calls.append(f'{invoke};')
                verify = f'instance.hit == {n}'
            if actions:
                # Verify both a null argument and a live action, including
                # the method's result and the receiver's side effects.
                calls.extend([f'boolean empty{n} = {verify} && instance.runs == 0;',
                              'instance.hit = 0;'])
                for i in actions:
                    helpers.add(args[i])
                    # The receiver can implement several action interfaces.
                    # Keep the static type used to select the null overload.
                    if subclass or shapes[name, len(args)] > 1:
                        calls.append(f'{values[i]} = instance;')
                    else:
                        values[i] = 'instance'
                    if args[i] == 'Ljava/util/concurrent/Callable;':
                        # Callable.call declares a checked exception, but submit does not.
                        body += (f' if (a{i} != null) {{ try {{ if (!"task".equals(a{i}.call())) hit = -1; }}'
                                 ' catch (Exception e) { hit = -1; } }')
                    elif args[i] == 'Ljava/util/function/IntFunction;':
                        body += f' if (a{i} != null && !"mapped".equals(a{i}.apply(-17))) hit = -1;'
                    else:
                        op = 'run()' if args[i] == 'Ljava/lang/Runnable;' else 'accept(null)'
                        body += f' if (a{i} != null) {{ a{i}.{op}; }}'
                live = f'{target}.{name}({", ".join(values)})'
                if result == 'V':
                    calls.append(f'{live};')
                elif result.startswith('['):
                    # Check the second result independently of the null-action call.
                    calls.append(f'{spelling(result)} live{n} = {live};')
                    verify = verify.replace(f'returned{n}', f'live{n}')
                else:
                    verify = verify.replace(invoke, live)
                verify += f' && empty{n} && instance.runs == {len(actions)}'
            if result != 'V':
                body += f' return {value};'
            if descriptor is None:
                calls.append(f'{guard} = {verify} && {guard};')
            else:
                if inherited:
                    verify += f' && {guard}'
                calls.append(f'System.out.println({verify});')
            if actions:
                calls.append('instance.runs = 0;')
            members.append(f'public {spelling(result)} {name}({params}) {{ {body} }}')
    if helpers:
        names.extend(sorted(spelling(t) for t in helpers))
        members.append('int runs;')
        if 'Ljava/lang/Runnable;' in helpers:
            members.append('public void run() { runs += 1; }')
        if 'Ljava/util/concurrent/Callable;' in helpers:
            members.append('public Object call() { runs += 1; return "task"; }')
        if 'Ljava/util/function/IntFunction;' in helpers:
            members.append('public Object apply(int value) { runs += value == -17 ? 1 : -1; return "mapped"; }')
        if 'Ljava/util/function/Consumer;' in helpers:
            members.append('public void accept(Object value) { runs += value == null ? 1 : -1; }')
    # InvocationHandler.invoke can propagate Throwable through its interface.
    throws = 'Throwable' if prefix.startswith('Java') else 'Exception'
    if subclass and len(batch) != 1:
        raise ValueError('A Java receiver must have exactly one superclass')
    bases = 'implements ' + ', '.join(names)
    if subclass:
        bases = 'extends ' + names[0] + (' implements ' + ', '.join(names[1:]) if helpers else '')
    source = '\n'.join(imports + [f'public class {cls} {bases} {{',
                        'int hit;', *members, f'public static void main(String[] args) throws {throws} {{',
                        f'{cls} instance = new {cls}();', *calls, '}', '}', ''])
    return dict(name=cls, ids=ids, source=source)


def action_names(imports):
    # The app class also implements the live arguments. Keep listeners
    # declaring their own run or accept methods in separate batches.
    return {FUNCTIONS[t].partition('(')[0] for t in imports.values() if t in FUNCTIONS}


def member_names(owner, types, nested):
    # Two unrelated default implementations can conflict even when neither
    # is exercised. Reserve all inherited instance names in the app class.
    pending, seen = [owner], set()
    while pending:
        key = pending.pop()
        if key in seen or key == 'java/lang/Object':
            continue
        seen.add(key)
        yield from nested.get(key, ())
        _, bases, members = types[key]
        pending.extend(bases)
        for flags, name, _ in members:
            if flags & 1 and not flags & 8:
                yield name.decode('ascii')


def batches(interfaces, prefix='', *, types=None, qualified=False):
    # Java inherits member types too. A nested Factory, for example,
    # can hide LayoutInflater.Factory in the generated receiver.
    nested = {}
    for key in types or ():
        enclosing, separator, simple = key.rpartition('$')
        if separator:
            nested.setdefault(enclosing, set()).add(simple)
    groups = []
    for owner, methods in interfaces:
        keys = {owner.replace('$', '/').split('/')[-1], *(m[0] for m in methods)}
        # A self reference uses the import of the interface itself.
        dependencies = [t for t in references(methods) if t != 'L' + owner + ';']
        refs = {java_type(t): t for t in dependencies}
        if not qualified and (len(refs) != len(dependencies) or keys.intersection(refs.keys() | action_names(refs))):
            raise ValueError('Ambiguous imports in ' + owner)
        if types is not None:
            keys.update(member_names(owner, types, nested))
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
    return [probe(batch, i, prefix, qualified=qualified) for i, (_, _, batch) in enumerate(groups)]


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
    boot, xml = boot_sets(types), xml_sets(types)
    additional = [row for _, rows in additional_sets(types) for row in rows]
    text = header(interfaces + shared + java + boot + additional, pin['sha256'], xml + framework_sets(types))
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
        probes = batches(interfaces, types=types) + batches(shared, 'Shared', types=types)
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
