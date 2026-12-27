# Covers: stdlib.pyexpat.ExpatError.add_note stdlib.pyexpat.ExpatError.args stdlib.pyexpat.ExpatError.with_traceback stdlib.pyexpat.error stdlib.pyexpat.error.add_note stdlib.pyexpat.error.args stdlib.pyexpat.error.with_traceback stdlib.xml.etree.ElementTree.ParseError.add_note stdlib.xml.etree.ElementTree.ParseError.args stdlib.xml.etree.ElementTree.ParseError.with_traceback stdlib.xml.parsers.expat.ExpatError stdlib.xml.parsers.expat.ExpatError.add_note stdlib.xml.parsers.expat.ExpatError.args stdlib.xml.parsers.expat.ExpatError.with_traceback stdlib.xml.parsers.expat.error stdlib.xml.parsers.expat.error.add_note stdlib.xml.parsers.expat.error.args stdlib.xml.parsers.expat.error.with_traceback
import pyexpat
import xml.etree.ElementTree as ElementTree
import xml.parsers.expat as expat


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(pyexpat.ExpatError('failure'), pyexpat.ExpatError.args,
      pyexpat.ExpatError.add_note, pyexpat.ExpatError.with_traceback)
check(pyexpat.error('failure'), pyexpat.error.args,
      pyexpat.error.add_note, pyexpat.error.with_traceback)
check(expat.ExpatError('failure'), expat.ExpatError.args,
      expat.ExpatError.add_note, expat.ExpatError.with_traceback)
check(expat.error('failure'), expat.error.args,
      expat.error.add_note, expat.error.with_traceback)
check(ElementTree.ParseError('failure'), ElementTree.ParseError.args,
      ElementTree.ParseError.add_note, ElementTree.ParseError.with_traceback)
