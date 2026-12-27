# Covers: stdlib.locale
import locale

for name in ('C', 'POSIX', 'C.UTF-8', 'de', 'de_at:utf8', 'de_DE.UTF-8@euro',
             'FR_fr@euro', 'en_US.ascii', 'en_GB.latin1', 'it_IT@custom', 'sr_RS@latin',
             'zh_CN.gb2312', 'ja_JP.SJIS', 'ru_RU.koi8-r', 'no-such-region.abc', ''):
    print(name, locale.normalize(name))
print(len(locale.locale_alias), len(locale.locale_encoding_alias))
locale.locale_alias['custom'] = 'de_AT.UTF-8'
print(locale.normalize('CUSTOM'), locale.normalize('custom@other'))
