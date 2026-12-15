# Covers: stdlib.getopt
import getopt

argv = ['-vvofile', '--col=red', '-o', '--', 'project', '-v']
print(getopt.getopt(argv, 'vo:', ['color=', 'count=']))
print(argv)
print(getopt.getopt(('-a', '--', '-b', 'c'), 'ab'))
print(getopt.getopt(['--log=', '--log=one=two', '--loose'], '', ['log=', 'logger', 'loose']))
print(getopt.getopt(['--ver', '-'], '', 'version'))
print(getopt.getopt(args=['-q', '-', '-v'], shortopts='qv'))
