# Covers: stdlib.cmd
import cmd

app = cmd.Cmd()
print(app.prompt, app.completekey, app.use_rawinput)
print(app.parseline('?info'), app.onecmd('unknown'))
app.do_help('help')
print(app.cmdqueue, app.lastcmd)
