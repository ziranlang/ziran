# Covers: stdlib.io.BufferedReader stdlib.io.BufferedWriter stdlib.io.BufferedRandom
# Reads: stdlib.io.BufferedRWPair.closed stdlib.io.BufferedRandom.closed stdlib.io.BufferedRandom.mode stdlib.io.BufferedRandom.name stdlib.io.BufferedRandom.raw stdlib.io.BufferedReader.closed stdlib.io.BufferedReader.mode stdlib.io.BufferedReader.name stdlib.io.BufferedReader.raw stdlib.io.BufferedWriter.closed stdlib.io.BufferedWriter.mode stdlib.io.BufferedWriter.name stdlib.io.BufferedWriter.raw stdlib.io.FileIO.closed
import io

for cls, mode in ((io.BufferedWriter, 'w'), (io.BufferedReader, 'r'), (io.BufferedRandom, 'r+')):
    raw = io.FileIO('payload', mode)
    with cls(raw) as item:
        print(item.mode, item.name, item.raw is raw, item.closed)
    print(item.closed, raw.closed)
source = io.BytesIO()
output = io.BytesIO()
pair = io.BufferedRWPair(source, output)
print(pair.closed)
pair.close()
print(pair.closed)
