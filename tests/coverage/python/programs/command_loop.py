# Covers: stdlib.cmd
import cmd
from io import StringIO


class Commands(cmd.Cmd):
    use_rawinput = False
    prompt = 'run> '

    def preloop(self):
        self.events = []

    def precmd(self, line):
        return line.replace('say ', 'echo ')

    def postcmd(self, stop, line):
        self.events.append((stop, line, self.lastcmd))
        return stop

    def postloop(self):
        print(self.events)

    def do_echo(self, arg):
        self.stdout.write('echo ' + arg + '\n')

    def do_shell(self, arg):
        self.stdout.write('shell ' + arg + '\n')

    def help_echo(self):
        self.stdout.write('repeat the text\n')

    def do_EOF(self, arg):
        return True


sink = StringIO()
session = Commands(stdin=StringIO('say hello\n\n!pwd\r\n?echo\n?missing\nunknown arg\n'), stdout=sink)
session.cmdqueue.extend(['echo first', 'echo second'])
for line in ('  ', ' ?echo', '!demo', '--', 'abc_23-x', 'écho'):
    print(session.parseline(line))
session.cmdloop('begin')
print(repr(sink.getvalue()))
print(session.completenames('e'), sorted(session.complete_help('e')))
