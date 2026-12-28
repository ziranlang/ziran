# Covers: stdlib.smtplib stdlib.email
from email.utils import parseaddr, getaddresses
from smtplib import quoteaddr, quotedata

for address in ('', '<>', 'a@example.org', 'User (dept) <name@example.org>',
                '"Last, First" <test@example.org>', 'a@example.org,b@example.org',
                '"name@me"@example.org', 'a@b@c', 'x <y@z', 'bad) <a@b>', 'user@[127.0.0.1]'):
    print(parseaddr(address), parseaddr(address, strict=False), quoteaddr(address))
print(getaddresses(['"Last, First" <a@example.org>', 'a@b, other@example.org']))
for text in ('', '.', '.\r\n..\n.\r.', 'a\rb\nc\r\nd', '...\r\r\n.tail'):
    print(repr(quotedata(text)))
