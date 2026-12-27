# Covers: builtin.__debug__
import builtins

print(__debug__, __debug__ is builtins.__debug__)
if __debug__:
    print('checking assertions')
