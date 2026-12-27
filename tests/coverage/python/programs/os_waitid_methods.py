# Covers: stdlib.os.waitid_result
# Calls: stdlib.os.waitid_result.count stdlib.os.waitid_result.index
import os

info = os.waitid_result(sequence=(12, 0, 17, 0, os.CLD_EXITED))
print(info.count(0), info.index(0, 2), info.count(12), info.index(17))
for seq in ((), (1, 2, 3, 4, 5, 6)):
    try:
        os.waitid_result(seq)
    except TypeError as error:
        print(str(error))
