# Covers: stdlib.os stdlib.posixpath stdlib.urllib stdlib.argparse stdlib.urllib.parse
# Calls: stdlib.argparse.ArgumentParser stdlib.argparse.ArgumentParser.add_argument stdlib.argparse.ArgumentParser.parse_args stdlib.os.path.join stdlib.posixpath.basename stdlib.urllib.parse.parse_qs stdlib.urllib.parse.quote
import argparse
import os.path
import posixpath
import urllib.parse

parser = argparse.ArgumentParser(prog='paths')
parser.add_argument('directory')
parser.add_argument('--file', default='notes.txt')
args = parser.parse_args(['a/b', '--file', 'new notes.txt'])
path = os.path.join(args.directory, args.file)
print(posixpath.basename(path), urllib.parse.quote(path))
print(urllib.parse.parse_qs('tag=a&tag=b')['tag'])
