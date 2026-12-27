# Covers: stdlib.configparser
# Reads: stdlib.configparser.DuplicateOptionError.args stdlib.configparser.DuplicateSectionError.args stdlib.configparser.InterpolationDepthError.args stdlib.configparser.InterpolationError.args stdlib.configparser.InterpolationMissingOptionError.args stdlib.configparser.InterpolationSyntaxError.args stdlib.configparser.MissingSectionHeaderError.args stdlib.configparser.MultilineContinuationError.args stdlib.configparser.NoOptionError.args stdlib.configparser.NoSectionError.args stdlib.configparser.ParsingError.args
import configparser as c

for error in (c.DuplicateOptionError('main', 'key'), c.DuplicateSectionError('server'),
              c.InterpolationDepthError('key', 'main', 'raw'),
              c.InterpolationError('key', 'main', 'unexpanded variable'),
              c.InterpolationMissingOptionError('key', 'main', 'raw', 'missing'),
              c.InterpolationSyntaxError('key', 'main', 'bad token'),
              c.MissingSectionHeaderError('conf', 2, 'x'),
              c.MultilineContinuationError('conf', 4, ' value'),
              c.NoOptionError('key', 'main'), c.NoSectionError('main'), c.ParsingError('conf')):
    print(error.args, isinstance(error, c.Error))
