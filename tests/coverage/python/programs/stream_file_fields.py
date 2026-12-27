# Covers: stdlib.io.FileIO
# Reads: stdlib.io.FileIO.closed stdlib.io.FileIO.closefd stdlib.io.FileIO.mode
import io

for mode in ('w', 'a+', 'wb+', 'rb', 'r+'):
    raw = io.FileIO('mode.dat', mode)
    print(raw.mode, raw.closed, raw.closefd)
    raw.close()
    print(raw.closed)
try:
    io.FileIO('mode.dat', closefd=False)
except ValueError as error:
    print(str(error))
