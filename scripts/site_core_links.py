"""Connect coverage suites with SDK package names in both directions."""

REPORTS = {'asm':'x86-64', 'gdx':'libgdx', 'love':'love', 'mui':'mui', 'numpy':'numpy', 'python':'python',
           'python-datetime':'datetime', 'python-random':'random', 'python-re':'re', 'python-struct':'struct',
           'python-urllib':'requests', 'raylib':'raylib', 'react':'react', 'requests':'requests', 'terminal':'xterm',
           'ip':'ip', 'tcpip':'tcpip', 'json':'json', 'text':'commonmark', 'csv':'csv', 'zip':'compression'}


def consumer_links(suite):
    names = [name for name, report in REPORTS.items() if report == suite]
    if len(names) == 1:
        return f'<a href="/core?consumer={names[0]}">Core modules</a>'
    return '\n'.join(f'<a href="/core?consumer={name}">Core modules · {name}</a>' for name in names)
