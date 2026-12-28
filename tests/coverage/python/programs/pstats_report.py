# Covers: stdlib.pstats
import io
import pstats

# CPython 3.13.5 cProfile recorded the calls made by sum(recurse(n) for n
# in range(6)), where recurse descends to zero. Keep the actual timings
# fixed so every engine processes the same calls and floating-point data.
profile = bytes.fromhex(
    'fb2903da017ee900000000fa1e3c6275696c742d696e206d6574686f64206275696c74696e'
    '732e73756d3e2905e9010000007204000000679ffe793b3e31bd3e67c8968a32c0aadf3e7b'
    '2903da1073616d706c652f7669736974732e7079e904000000da05746f74616c2904720400'
    '00007204000000679ffe793b3e31bd3e67c8968a32c0aadf3e302903720500000072040000'
    '00da07726563757273652905e906000000e915000000670cb8df888b2fcc3e670cb8df888b'
    '2fcc3e7b29037205000000720400000072080000002904e90f000000e905000000672519a4'
    'a67e5abc3e672519a4a67e5abc3e29037205000000720c000000da093c67656e657870723e'
    '29047209000000720900000067f4561b6b9804bc3e670cb8df888b2fcc3e30290372050000'
    '00720c000000720d0000002905e907000000720e00000067347678be558dc43e672017aca3'
    '705ed83e7b29037201000000720200000072030000002904720e000000720e000000673476'
    '78be558dc43e672017aca3705ed83e30290372050000007206000000720700000029057204'
    '000000720400000067347678be558dc43e67f168e388b5f8e43e7b30290372010000007202'
    '000000fa303c6d6574686f64202764697361626c6527206f6620275f6c7370726f662e5072'
    '6f66696c657227206f626a656374733e2905720400000072040000006720345053aac8d13e'
    '6720345053aac8d13e7b3030'
)
with open('calls.prof', 'wb') as file:
    file.write(profile)
output = io.StringIO()
report = pstats.Stats('calls.prof', stream=output)
print(report.total_calls, report.prim_calls, len(report.stats), report.total_tt > 0)
print(report.sort_stats(pstats.SortKey.CALLS) is report, report.fcn_list[0])
print(report.strip_dirs().sort_stats('name', 'line').fcn_list)
print(report.reverse_order().fcn_list)
report.calc_callees()
for caller, callees in sorted(report.all_callees.items()):
    print(caller, sorted(callees.keys()))
report.dump_stats('again.prof')
other = pstats.Stats('again.prof', stream=output)
print(report.stats == other.stats)
report.add(other)
print(report.total_calls, report.prim_calls)
summary = report.get_stats_profile()
for name, row in sorted(summary.func_profiles.items()):
    print(name, row.ncalls, row.file_name, row.line_number)
report.sort_stats('nfl').print_callers('recurse').print_callees('total')
print(output.getvalue())
for key in ('tottime', 'ncalls', 'cumtime', 'module'):
    print(pstats.SortKey(key).value)
try:
    report.sort_stats('nfl', 1)
except TypeError as error:
    print(str(error))
