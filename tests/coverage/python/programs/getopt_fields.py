# Covers: stdlib.getopt.GetoptError.msg stdlib.getopt.GetoptError.opt stdlib.getopt.error.msg stdlib.getopt.error.opt
import getopt

print(repr(getopt.GetoptError.msg), repr(getopt.GetoptError.opt))
print(repr(getopt.error.msg), repr(getopt.error.opt))
for cls in (getopt.GetoptError, getopt.error):
    exc = cls('option requires an argument', 'output')
    print(exc.msg, exc.opt, str(exc), exc.args)
print(getopt.error.msg, getopt.GetoptError.opt)
