# Covers: stdlib.os.waitid_result stdlib.os.waitid_result.n_fields stdlib.os.waitid_result.n_unnamed_fields stdlib.os.waitid_result.n_sequence_fields
# Reads: stdlib.os.waitid_result.si_pid stdlib.os.waitid_result.si_uid stdlib.os.waitid_result.si_signo stdlib.os.waitid_result.si_status stdlib.os.waitid_result.si_code
import os

print(os.waitid_result.n_fields, os.waitid_result.n_sequence_fields, os.waitid_result.n_unnamed_fields)
info = os.waitid_result((42, 1001, 17, 9, os.CLD_KILLED))
print(info, tuple(info))
print(info.si_pid, info.si_uid, info.si_signo, info.si_status, info.si_code)
try:
    info.si_pid = 0
except AttributeError as error:
    print(str(error))
