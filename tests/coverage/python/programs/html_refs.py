# Covers: stdlib.html.unescape stdlib.html.escape
import html

for text in ('nothing to do', '&lt;b&gt;🎈&amp;é', '&NotEqualTilde; &Afr; &acE;',
             '&copy is &notit; &notin; &amp;amp;', '&x; &#; &#x; &#xG; &#1a; &&amp;',
             'a&#x0D;b&#x80; &#x9f; &#x81; &#xFDD0; &#x1FFFE;',
             '&#0; &#xD800; &#x110000; &#x1F602; &#128578',
             '&CounterClockwiseContourIntegral; &AEligZ &amp= &zwnj;',
             'a\x00b&#0;\x00', '&NotEqualTilde;&fjlig;&ThickSpace;'):
    print([ord(c) for c in html.unescape(s=text)])
    print(html.unescape(html.escape(text)) == text)
for arg in (b'abc', 1, None):
    try:
        html.unescape(arg)
    except TypeError as error:
        print(str(error))
