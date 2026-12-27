# Covers: stdlib.getopt.GetoptError.add_note stdlib.getopt.GetoptError.args stdlib.getopt.GetoptError.with_traceback stdlib.getopt.error.add_note stdlib.getopt.error.args stdlib.getopt.error.with_traceback stdlib.json.JSONDecodeError.add_note stdlib.json.JSONDecodeError.args stdlib.json.JSONDecodeError.with_traceback stdlib.tabnanny.NannyNag.add_note stdlib.tabnanny.NannyNag.args stdlib.tabnanny.NannyNag.with_traceback stdlib.tokenize.TokenError.add_note stdlib.tokenize.TokenError.args stdlib.tokenize.TokenError.with_traceback stdlib.tomllib.TOMLDecodeError.add_note stdlib.tomllib.TOMLDecodeError.args stdlib.tomllib.TOMLDecodeError.with_traceback
import getopt
import json
import tabnanny
import tokenize
import tomllib


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(getopt.GetoptError('failure'), getopt.GetoptError.args,
      getopt.GetoptError.add_note, getopt.GetoptError.with_traceback)
check(getopt.error('failure'), getopt.error.args,
      getopt.error.add_note, getopt.error.with_traceback)
check(tokenize.TokenError('line', (4, 7)), tokenize.TokenError.args,
      tokenize.TokenError.add_note, tokenize.TokenError.with_traceback)
check(json.JSONDecodeError('syntax', 'input', 2), json.JSONDecodeError.args,
      json.JSONDecodeError.add_note, json.JSONDecodeError.with_traceback)
check(tomllib.TOMLDecodeError('failure'), tomllib.TOMLDecodeError.args,
      tomllib.TOMLDecodeError.add_note, tomllib.TOMLDecodeError.with_traceback)
check(tabnanny.NannyNag(4, 'indent', 'text'), tabnanny.NannyNag.args,
      tabnanny.NannyNag.add_note, tabnanny.NannyNag.with_traceback)
