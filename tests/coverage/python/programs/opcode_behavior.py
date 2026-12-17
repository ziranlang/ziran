# Covers: stdlib._opcode
import _opcode as core
import _opcode_metadata as metadata

class Index:
    def __index__(self):
        return 83

for name in ['is_valid', 'has_arg', 'has_const', 'has_name', 'has_jump',
             'has_free', 'has_local', 'has_exc']:
    function = getattr(core, name)
    print(name, [function(op) for op in range(-2, 271)])
    print('index', function(Index()), function(opcode=83))
    for value in [None, '83', 1.25, 2**100, -(2**100)]:
        try:
            function(value)
        except (TypeError, OverflowError) as error:
            print(type(error).__name__)

for name, op in metadata.opmap.items():
    for arg in [None, -2, -1, 0, 1, 2, 3, 17, 255, 256, 65535,
                2**31-1, 2**32, 2**53+1, 2**63-1, -(2**63)]:
        for jump in [None, False, True]:
            try:
                result = core.stack_effect(op, arg, jump=jump)
                print(name, arg, jump, result)
            except ValueError as error:
                print(name, arg, jump, type(error).__name__)

for name, op in metadata._specialized_opmap.items():
    try:
        print(name, core.stack_effect(op, 1))
    except ValueError as error:
        print(name, type(error).__name__)

for op in [-2, -1, 255, 268, 1000]:
    try:
        print(core.stack_effect(op))
    except ValueError as error:
        print('invalid', op, str(error))
for jump in [0, 1, 'yes', []]:
    try:
        core.stack_effect(83, jump=jump)
    except ValueError as error:
        print('jump', str(error))
for call in [lambda: core.stack_effect(), lambda: core.stack_effect(opcode=83),
             lambda: core.stack_effect(83, 1, False),
             lambda: core.stack_effect(83, unused=1)]:
    try:
        call()
    except TypeError as error:
        print('signature', type(error).__name__)

for function in [core.get_nb_ops, core.get_intrinsic1_descs, core.get_intrinsic2_descs]:
    first = function()
    print(first)
    first.append('probe')
    print('fresh', first is not function(), 'probe' not in function())
print(core.get_specialization_stats())
