# Covers: stdlib.cmd
from cmd import Cmd
from io import StringIO


class Console(Cmd):
    def do_list(self, arg):
        '''List files.

        With an argument, list a single directory.
        '''

    def do_echo(self, arg):
        self.stdout.write(arg)

    def help_flags(self):
        self.stdout.write('options\n')


sink = StringIO()
app = Console(stdin=StringIO(), stdout=sink)
for line in ('help', '?list', '?flags', '?echo', '?bad'):
    app.onecmd(line)
print(repr(sink.getvalue()))
print(sorted(app.complete_help('')), app.completenames('l'), app.completedefault(''))
