# Covers: stdlib.encodings.CodecRegistryError
# Reads: stdlib.encodings.CodecRegistryError.args
from encodings import CodecRegistryError

for error in (CodecRegistryError(), CodecRegistryError('name'), CodecRegistryError(1, 2)):
    print(error.args, str(error))
    error.args = ['changed']
    print(error.args, str(error))
