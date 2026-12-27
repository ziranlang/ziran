# Covers: stdlib.encodings.aliases
import encodings

aliases = encodings.aliases.aliases
print(encodings.aliases.__name__, len(aliases), len(set(aliases.values())))
print(list(aliases.items())[:3], list(aliases.items())[-3:])
for alias in ('latin1', 'u8', 'cp65001', 'us_ascii', 'ansi_x3.4_1968', 'iso_ir_100', 'rot13', 'sjis', 'zlib', 'missing'):
    print(alias, aliases.get(alias))
for name in ('ascii', 'utf_8', 'latin_1'):
    matches = [key for key in aliases if aliases[key] == name]
    print(matches)
    for key in matches:
        codec = encodings.search_function(key)
        print(key, codec.name, codec.encode('aéΩ', 'replace'))
aliases['trial_42'] = 'utf_8'
trial = encodings.search_function('trial-42')
print(trial.name, trial.encode('雪'))
aliases['trial_42'] = 'ascii'
print(encodings.search_function('trial-42') is trial, encodings.search_function('trial_42').name)
import codecs
aliases['portable_alias'] = 'latin_1'
print(codecs.lookup('portable-alias').encode('café'))
print(encodings.search_function('absent_42'))
aliases['absent_42'] = 'ascii'
print(encodings.search_function('absent_42'))
