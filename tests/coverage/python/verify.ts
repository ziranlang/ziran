// Each target needs an actual syntax node, builtin use, import or Tk export
// reference. Keep the declared targets narrow so failures remain attributable.
export const verify = `import ast, builtins, json, sys
source = open(sys.argv[1], encoding='utf8').read()
lines = source.splitlines()
targets = lines[0].removeprefix('# Covers: ').split()
stdin = ''
if len(lines) > 1 and lines[1].startswith('# Stdin: '):
    stdin = json.loads(lines[1].removeprefix('# Stdin: '))
if not isinstance(stdin, str):
    raise ValueError('Stdin must be a JSON string')
nodes = list(ast.walk(ast.parse(source)))
found = {type(node).__name__ for node in nodes}
modules, aliases = set(), {}
for node in nodes:
    if isinstance(node, ast.Import):
        for item in node.names:
            modules.add(item.name.split('.')[0])
            aliases[item.asname or item.name.split('.')[0]] = item.name if item.asname else item.name.split('.')[0]
    if isinstance(node, ast.ImportFrom) and node.module:
        modules.add(node.module.split('.')[0])
        for item in node.names:
            aliases[item.asname or item.name] = node.module + '.' + item.name
for module in modules:
    found.add(('stdlib.' if module in sys.stdlib_module_names else 'package.') + module)
for node in nodes:
    if isinstance(node, ast.Constant) and (node.value is None or isinstance(node.value, bool)):
        found.add('builtin.' + str(node.value))
    if isinstance(node, ast.Name) and isinstance(node.ctx, ast.Load) and hasattr(builtins, node.id):
        found.add('builtin.' + node.id)
    if isinstance(node, (ast.Name, ast.Attribute)) and isinstance(node.ctx, ast.Load):
        parts = ast.unparse(node).split('.')
        if hasattr(builtins, parts[0]):
            found.add('builtin.' + '.'.join(parts))
        parts[0] = aliases.get(parts[0], '')
        name = '.'.join(parts)
        if name.split('.')[0] in sys.stdlib_module_names:
            found.add('stdlib.' + name)
        if name.startswith('tkinter.'):
            found.add(name.removeprefix('tkinter.') if name.startswith('tkinter.ttk.') else name)
if not targets or set(targets) - found or len(targets) != len(set(targets)):
    raise ValueError(f'Invalid coverage targets: {set(targets) - found} in {sys.argv[1]}')
receiver = None
if len(lines) > 1 and lines[1].startswith('# Calls: '):
    receiver = '@stdlib'
elif len(lines) > 1 and lines[1].startswith('# Reads: '):
    receiver = '@reads'
elif len(lines) > 1 and lines[1].startswith('# Observe: '):
    receiver = lines[1].removeprefix('# Observe: ')
    if not receiver.isidentifier() or 'tkinter' not in modules:
        raise ValueError(f'Invalid Tk receiver in {sys.argv[1]}')
print(json.dumps(dict(targets=targets, gui='tkinter' in modules, stdin=stdin, receiver=receiver)))`;
