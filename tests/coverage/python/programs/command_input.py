# Covers: stdlib.cmd
# Stdin: "show café\nshow Δ\n\nquit now\n"
from cmd import Cmd
from io import StringIO


class Cli(Cmd):
    def do_show(self, arg):
        print(repr(arg))

    def do_quit(self, arg):
        print('quit', arg)
        return True

    def do_EOF(self, arg):
        print('ended')
        return True


app = Cli(completekey=None, stdin=StringIO())
app.cmdloop()
print(app.lastcmd)
app.cmdloop()
print(repr(app.lastcmd))
