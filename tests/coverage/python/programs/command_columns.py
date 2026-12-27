# Covers: stdlib.cmd
from cmd import Cmd
from io import StringIO

sink = StringIO()
app = Cmd(completekey=None, stdin=StringIO(), stdout=sink)
print(app.parseline('!who'), app.onecmd('!who'), app.lastcmd)
for width in (3, 10, 19, 80):
    app.columnize(['a', 'bb', 'c', 'dddd', 'echo', 'f', 'gs'], width)
app.columnize([])
app.columnize(['item'])
try:
    app.columnize([0, 'ok', None])
except TypeError as exc:
    print(str(exc))
app.print_topics('Names', ['one', 'two', 'three'], 3, 16)
print(repr(sink.getvalue()))
