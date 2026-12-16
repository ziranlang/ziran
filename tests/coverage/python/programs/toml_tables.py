# Covers: stdlib.tomllib
import tomllib

src = '''name = "ZX" # comment
active = true
runner.args = ["--strict", "a,b",]
runner.env = { mode = 'release', features.web = true }
[targets."web.v2"]
entry = "index.py"
[[targets.native]]
arch = "x64"
[targets.native.flags]
opt = 2
[[targets.native]]
arch = "arm64"
[targets.native.flags]
opt = 3
[[targets.native.assets]]
path = 'demo.bin'
'''
print(tomllib.loads(src))
print(tomllib.loads('"".a=3\n["b".c]\n"a=b" = false\n[b]\nx=4'))
print(tomllib.loads('# nothing\r\n'))
