# Covers: stdlib.codecs stdlib.codecs.getincrementaldecoder
import codecs

binary = b'\x00abc\x80\xff\xc3\xa9\xf0\x9f\x8c\xb1\xe2\x82'
for encoding in ('ascii', 'utf-8', 'latin-1'):
    value = binary.decode(encoding, 'surrogateescape')
    print(encoding, [ord(c) for c in value], value.encode(encoding, 'surrogateescape') == binary)
    decoder = codecs.getincrementaldecoder(encoding)('surrogateescape')
    for cut in range(len(binary) + 1):
        decoder.reset()
        head = decoder.decode(binary[:cut])
        tail, flag = decoder.getstate()
        rest = decoder.decode(binary[cut:], True)
        print(cut, len(head), tail, flag, head + rest == value)
text, consumed = codecs.ascii_decode(binary, 'surrogateescape')
print(consumed, codecs.ascii_encode(text, 'surrogateescape'))
print(codecs.latin_1_encode(text, 'surrogateescape'))
for raw in (b'\xed\xa0', b'\xed\xbf\xbf', b'\xe2\x82A', b'\xf4\x90', b'\xf0\x9f\x8c', b'\xc0\x80'):
    for final in (False, True):
        text, consumed = codecs.utf_8_decode(raw, 'surrogateescape', final)
        print(raw, final, [ord(c) for c in text], consumed, codecs.utf_8_encode(text, 'surrogateescape'))
for text in ('é', chr(0xdc7f), chr(0xdd00), chr(0xd800)):
    try:
        print(text.encode('ascii', 'surrogateescape'))
    except UnicodeEncodeError as error:
        print(str(error))
