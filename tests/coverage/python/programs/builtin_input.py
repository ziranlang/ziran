# Covers: builtin.input
# Stdin: "Renée 🐍\n\n42\r\nlast"
import builtins

print(repr(input('Name → ')))
print(repr(input()))
print(repr(builtins.input('Value? ')))
print(repr(input()))
try:
    input('Done? ')
except EOFError as e:
    print(type(e).__name__, str(e))
try:
    input(prompt='bad')
except TypeError:
    print('positional only')
