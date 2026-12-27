# Covers: stdlib.configparser stdlib.configparser.ConverterMapping stdlib.configparser.SectionProxy
from configparser import ConfigParser, ConverterMapping, SectionProxy

cfg = ConfigParser()
cfg.read_string('[A]\nitems = red,green,blue\ncount = 12_345\nratio = 1_2.3_5\n')
section = cfg['A']
print(isinstance(cfg.converters, ConverterMapping), isinstance(section, SectionProxy))
print(list(cfg.converters), cfg.converters['int'] is None)
cfg.converters['csv'] = lambda value: value.split(',')
print(list(cfg.converters), cfg.getcsv('A', 'items'), section.getcsv('items'))
cfg.converters['csv'] = lambda value: len(value.split(','))
print(section.getcsv('items'), cfg.getcsv('absent', 'x', fallback=-1))
del cfg.converters['csv']
print(list(cfg.converters), hasattr(section, 'getcsv'), hasattr(cfg, 'getcsv'))
print(section.getint('count'), section.getfloat('ratio'))
try:
    cfg.converters[''] = str
except ValueError as e:
    print(e)
