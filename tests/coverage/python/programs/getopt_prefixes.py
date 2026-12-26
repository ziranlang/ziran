# Covers: stdlib.getopt
# Calls: stdlib.getopt.GetoptError stdlib.getopt.getopt stdlib.getopt.gnu_getopt
import getopt as cli

print(cli.getopt(['--mode=test', '--mocha', '--moch'], '', ('mode=', 'mocha', 'model')))
print(cli.getopt(['--go', '--gone', '--go'], '', ('go', 'go=', 'gone')))
print(cli.getopt(['-ééλδοκιμή', '-🎵'], 'éλ:🎵'))
print(cli.getopt(['--café=☕'], '', 'café='))
args = ['file', '-o']
print(cli.getopt(args, 'o')[1] is args, cli.gnu_getopt(args, 'o')[1] is args)
print(cli.getopt(['-+', '+'], '+'))
print(cli.gnu_getopt(['-a', '--', 'one', '-b'], 'a'))
print(cli.GetoptError(opt='w', msg='invalid').args)
