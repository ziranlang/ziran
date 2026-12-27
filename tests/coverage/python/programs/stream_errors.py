# Covers: stdlib.io.UnsupportedOperation
# Calls: stdlib.io.BytesIO.detach stdlib.io.BytesIO.fileno stdlib.io.StringIO.detach stdlib.io.StringIO.fileno
import io

for stream in (io.BytesIO(), io.StringIO()):
    try:
        stream.detach()
    except io.UnsupportedOperation as error:
        print(type(error).__name__, str(error), error.args)
    try:
        stream.fileno()
    except io.UnsupportedOperation as error:
        print(type(error).__name__, str(error), error.args)
