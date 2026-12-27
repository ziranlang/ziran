# Covers: stdlib.tarfile.CompressionError stdlib.tarfile.CompressionError.add_note stdlib.tarfile.CompressionError.args stdlib.tarfile.CompressionError.with_traceback stdlib.tarfile.ExtractError stdlib.tarfile.ExtractError.add_note stdlib.tarfile.ExtractError.args stdlib.tarfile.ExtractError.with_traceback stdlib.tarfile.HeaderError.add_note stdlib.tarfile.HeaderError.args stdlib.tarfile.HeaderError.with_traceback stdlib.tarfile.ReadError stdlib.tarfile.ReadError.add_note stdlib.tarfile.ReadError.args stdlib.tarfile.ReadError.with_traceback stdlib.tarfile.StreamError stdlib.tarfile.StreamError.add_note stdlib.tarfile.StreamError.args stdlib.tarfile.StreamError.with_traceback stdlib.tarfile.TarError stdlib.tarfile.TarError.add_note stdlib.tarfile.TarError.args stdlib.tarfile.TarError.with_traceback
import tarfile


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(tarfile.TarError('failure'), tarfile.TarError.args,
      tarfile.TarError.add_note, tarfile.TarError.with_traceback)
check(tarfile.CompressionError('failure'), tarfile.CompressionError.args,
      tarfile.CompressionError.add_note, tarfile.CompressionError.with_traceback)
check(tarfile.ExtractError('failure'), tarfile.ExtractError.args,
      tarfile.ExtractError.add_note, tarfile.ExtractError.with_traceback)
check(tarfile.ReadError('failure'), tarfile.ReadError.args,
      tarfile.ReadError.add_note, tarfile.ReadError.with_traceback)
check(tarfile.StreamError('failure'), tarfile.StreamError.args,
      tarfile.StreamError.add_note, tarfile.StreamError.with_traceback)
check(tarfile.HeaderError('failure'), tarfile.HeaderError.args,
      tarfile.HeaderError.add_note, tarfile.HeaderError.with_traceback)
