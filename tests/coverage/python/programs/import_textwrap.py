# Covers: stdlib.textwrap stdlib.textwrap.TextWrapper stdlib.textwrap.dedent stdlib.textwrap.fill stdlib.textwrap.indent stdlib.textwrap.shorten stdlib.textwrap.wrap
# Calls: stdlib.textwrap.TextWrapper.fill stdlib.textwrap.TextWrapper.wrap
import textwrap

for text in ['Hello  world!', 'word-with-hyphens and--dashes here', 'abcdefghijk xyz',
             '  leading\tand new\nline', 'café 😀 data']:
    print(textwrap.wrap(text, 10))
    print(repr(textwrap.fill(text, 10, initial_indent='> ', subsequent_indent='  ')))
print(textwrap.wrap('one two three four five', 12, max_lines=1))
print(textwrap.wrap('longwordabcdefgh next', 5, break_long_words=False))
print(textwrap.wrap('one. Two! Next?', 12, fix_sentence_endings=True))
print(textwrap.wrap('a\tb\nc', 4, expand_tabs=False, replace_whitespace=False,
                    drop_whitespace=False))
print(repr(textwrap.dedent('  alpha\n    beta\n \t\n  gamma\n')))
print(repr(textwrap.dedent('\talpha\n beta')))
print(repr(textwrap.indent('hello\n\n \n world\r\n', '+ ')))
print(repr(textwrap.indent('hello\n\n', '+ ', lambda line: True)))
print(textwrap.shorten(' Hello\tworld and more ', 12))
print(textwrap.shorten('Hello world', 10, placeholder='...'))
wrapper = textwrap.TextWrapper(width=8, initial_indent='> ')
print(wrapper.wrap('one two three four'))
wrapper.width = 12
print(repr(wrapper.fill('one two three four')))
print(wrapper.wrap(text='one two three'))
print(textwrap.wrap('café-été 😀--😀 a_-b_ ١٢-٣٤', 5))
for operation in [lambda: textwrap.wrap('data', widht=5),
                  lambda: textwrap.wrap('data', 5, width=5),
                  lambda: textwrap.dedent('data', unknown=True),
                  lambda: textwrap.indent('data', '> ', extra=True)]:
    try:
        operation()
    except TypeError:
        print('invalid wrapping argument rejected')
for width in [0, -1]:
    try:
        textwrap.wrap('data', width)
    except ValueError:
        print('invalid width rejected')
