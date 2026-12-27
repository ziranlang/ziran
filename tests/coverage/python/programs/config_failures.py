# Covers: stdlib.configparser.DuplicateSectionError stdlib.configparser.InterpolationDepthError stdlib.configparser.InterpolationError stdlib.configparser.InterpolationMissingOptionError stdlib.configparser.InterpolationSyntaxError stdlib.configparser.MissingSectionHeaderError stdlib.configparser.MultilineContinuationError stdlib.configparser.NoOptionError stdlib.configparser.NoSectionError stdlib.configparser.ParsingError
# Calls: stdlib.configparser.DuplicateOptionError.add_note stdlib.configparser.DuplicateOptionError.with_traceback stdlib.configparser.DuplicateSectionError.add_note stdlib.configparser.DuplicateSectionError.with_traceback stdlib.configparser.InterpolationDepthError.add_note stdlib.configparser.InterpolationDepthError.with_traceback stdlib.configparser.InterpolationError.add_note stdlib.configparser.InterpolationError.with_traceback stdlib.configparser.InterpolationMissingOptionError.add_note stdlib.configparser.InterpolationMissingOptionError.with_traceback stdlib.configparser.InterpolationSyntaxError.add_note stdlib.configparser.InterpolationSyntaxError.with_traceback stdlib.configparser.MissingSectionHeaderError.add_note stdlib.configparser.MissingSectionHeaderError.with_traceback stdlib.configparser.MultilineContinuationError.add_note stdlib.configparser.MultilineContinuationError.with_traceback stdlib.configparser.NoOptionError.add_note stdlib.configparser.NoOptionError.with_traceback stdlib.configparser.NoSectionError.add_note stdlib.configparser.NoSectionError.with_traceback stdlib.configparser.ParsingError.add_note stdlib.configparser.ParsingError.with_traceback
import configparser as c

for error in (c.DuplicateOptionError('client', 'key', 'input', 4),
              c.DuplicateSectionError('client', 'input', 2),
              c.InterpolationDepthError('key', 'client', '%(key)s'),
              c.InterpolationError('key', 'client', 'bad variable'),
              c.InterpolationMissingOptionError('key', 'client', '%(x)s', 'x'),
              c.InterpolationSyntaxError('key', 'client', 'bad token'),
              c.MissingSectionHeaderError('input', 1, 'item = 12'),
              c.MultilineContinuationError('input', 3, '  item'),
              c.NoOptionError('item', 'client'), c.NoSectionError('missing'),
              c.ParsingError('input')):
    print(type(error).__name__, str(error))
    print(error.add_note('source line'), error.__notes__, error.with_traceback(None) is error)
