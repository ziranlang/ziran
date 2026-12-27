# Covers: stdlib.opcode
import opcode
from opcode import stack_effect
import _opcode_metadata

print(opcode.opmap is _opcode_metadata.opmap, opcode.hasjrel is opcode.hasjump)
print(opcode.cmp_op, opcode.HAVE_ARGUMENT, opcode.EXTENDED_ARG)
print(opcode.opname)
print(opcode.hasarg, opcode.hasconst, opcode.hasname, opcode.hascompare)
print(opcode.hasjump, opcode.hasjrel, opcode.hasjabs)
print(opcode.hasfree, opcode.haslocal, opcode.hasexc)
for name, code in opcode.opmap.items():
    if name != opcode.opname[code]:
        raise AssertionError(name)
    argument = 2 if code in opcode.hasarg else None
    for jump in (True, False):
        try:
            print(code, jump, stack_effect(code, argument, jump=jump))
        except ValueError as error:
            print(code, jump, type(error).__name__)
