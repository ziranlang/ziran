# Covers: stdlib.array.array
# Calls: stdlib.array.array.frombytes
import array

for code in 'BHIfd':
    values = array.array(code, [4])
    payload = array.array(code, [1, 2]).tobytes()
    print(values.frombytes(payload), values.tolist())
    print(values.frombytes(memoryview(payload)), values.tobytes().hex())
    if len(payload) > 2:
        try:
            values.frombytes(payload[:-1])
        except ValueError as error:
            print(str(error), values.tolist())
