# Covers: stdlib.zipapp.ZipAppError.add_note stdlib.zipapp.ZipAppError.args stdlib.zipapp.ZipAppError.with_traceback stdlib.zipfile.BadZipFile.add_note stdlib.zipfile.BadZipFile.args stdlib.zipfile.BadZipFile.with_traceback stdlib.zipfile.BadZipfile stdlib.zipfile.BadZipfile.add_note stdlib.zipfile.BadZipfile.args stdlib.zipfile.BadZipfile.with_traceback stdlib.zipfile.LargeZipFile stdlib.zipfile.LargeZipFile.add_note stdlib.zipfile.LargeZipFile.args stdlib.zipfile.LargeZipFile.with_traceback stdlib.zipfile.error stdlib.zipfile.error.add_note stdlib.zipfile.error.args stdlib.zipfile.error.with_traceback
import zipapp
import zipfile


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(zipfile.BadZipFile('failure'), zipfile.BadZipFile.args,
      zipfile.BadZipFile.add_note, zipfile.BadZipFile.with_traceback)
check(zipfile.BadZipfile('failure'), zipfile.BadZipfile.args,
      zipfile.BadZipfile.add_note, zipfile.BadZipfile.with_traceback)
check(zipfile.error('failure'), zipfile.error.args,
      zipfile.error.add_note, zipfile.error.with_traceback)
check(zipfile.LargeZipFile('failure'), zipfile.LargeZipFile.args,
      zipfile.LargeZipFile.add_note, zipfile.LargeZipFile.with_traceback)
check(zipapp.ZipAppError('failure'), zipapp.ZipAppError.args,
      zipapp.ZipAppError.add_note, zipapp.ZipAppError.with_traceback)
