# Covers: stdlib.string
# Calls: stdlib.string.capwords
import string
print(string.ascii_lowercase, string.hexdigits)
print(string.capwords('aBC    HELLo YOU'), string.capwords('one:twO', ':'))
