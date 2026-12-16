"""Compare the shared C99 writer byte-for-byte with pinned urllib3 fields."""
import subprocess
import sys
from urllib3.fields import RequestField
from urllib3.filepost import encode_multipart_formdata

part = RequestField('field\n"', bytes([0, 128, 255, 13, 10]), filename='café.bin', headers={'X-Part': 'yes'})
part.make_multipart(content_type='application/octet-stream')
expected, _ = encode_multipart_formdata([part], boundary='test-boundary')
actual = subprocess.check_output([sys.argv[1]])
assert actual == expected, (actual, expected)
print(f'PASS shared multipart writer: {len(actual)} exact bytes, binary payload and UTF-8/escaped headers')
