# Covers: stdlib._suggestions
from _suggestions import _generate_suggestions as suggest


for candidates, item in [([], 'none'), (['same'], 'same'), (['same', 'sane'], 'same'),
                         (['close', 'clone'], 'clove'), (['clone', 'close'], 'clove'),
                         (['apple', 'APPLE', 'Apple'], 'ApplE'), (['Z'], 'z'),
                         (['['], '{'), (['déjà', 'deja'], 'déja'), (['abc'], 'xyz'),
                         (['print', 'input'], 'prnt'), (['abcd'], 'abxcd'),
                         (['a' * 80 + 'A'], 'a' * 80 + 'a'), (['A' * 41], 'a' * 41),
                         (['a'] * 749, 'A'), (['a'] * 750, 'A')]:
    print(suggest(candidates, item))
for candidates, item in [(('one',), 'two'), (['ok', None], 'ok'), ([], 3), ([1] * 750, 'x')]:
    try:
        suggest(candidates, item)
    except TypeError as error:
        print(str(error))
