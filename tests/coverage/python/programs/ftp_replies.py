# Covers: stdlib.ftplib
import ftplib as ftp
from ftplib import parse150, parse227, parse229, parse257

peer = ('2001:db8::1', 21, 0, 0)
for reply in ('150 Opening binary mode (0 bytes).', '150 x (12 bytes) (12345678901 BYTES)',
              '150 opening', '150 x (１２ bytes)', '150 x (8 bytes)\n (9 bytes)'):
    print(parse150(reply))
for reply in ('227 Passive (127,0,0,1,12,34)', '227 001,02,03,4,0,0', '227 x=192,0,2,1,255,255.'):
    print(parse227(reply))
for reply in ('229 Extended (|||4567|)', '229 (!!!9!)', '229 (xxxyx)'):
    try:
        print(parse229(reply, peer))
    except ValueError as error:
        print(type(error).__name__, str(error))
for reply in ('257 "/a/π" created', '257 "a""b"""', '257 not quoted', '257 "open', '257 ""'):
    print(repr(parse257(reply)))
for parse, args in ((parse150, ('125 Ready',)), (parse227, ('200 OK',)),
                    (parse227, ('227 (127,0,0,1,5)',)), (parse227, ('227 １,2,3,4,5,6',)),
                    (parse229, ('227 (|||5|)', peer)), (parse229, ('229 bad', peer)),
                    (parse229, ('229 (|||12', peer)), (parse229, ('229 (|||4!)', peer)),
                    (parse229, ('229 (||4|)', peer)), (parse257, ('550 Missing',))):
    try:
        print(parse(*args))
    except ftp.all_errors as error:
        print(type(error).__name__, isinstance(error, ftp.Error), str(error))
