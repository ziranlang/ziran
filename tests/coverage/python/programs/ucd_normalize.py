# Covers: stdlib.unicodedata
from unicodedata import normalize, is_normalized, ucd_3_2_0

for convert, check in ((normalize, is_normalized),
                       (ucd_3_2_0.normalize, ucd_3_2_0.is_normalized)):
    for text in ('', 'e\u0301', 'Å\u0323', 'Á\u0327', 'ﬁ①', '가각한',
                 'A\0B\u0307', '😀a\u0308\u0301', 'x\U0001e030y',
                 '\U0002f868\U0002f874\U0002f91f\U0002f95f\U0002f9bf',
                 '\u1b06\ufa2e', 'A\u0300\u1c89\u0302', '\U0001ccd6\ufb03'):
        for form in ('NFD', 'NFC', 'NFKD', 'NFKC'):
            result = convert(form, text)
            print(form, [ord(ch) for ch in result], check(form, text), check(form, result))
    for operation in (convert, check):
        for form, text in [('bad', 'x'), ('bad', ''), (42, 'a'), ('NFC', 4)]:
            try:
                print(operation(form, text))
            except (TypeError, ValueError) as error:
                print(type(error).__name__, str(error))
