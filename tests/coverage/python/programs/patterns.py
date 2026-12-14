# Covers: Match MatchValue MatchSingleton MatchSequence MatchMapping MatchClass MatchStar MatchAs MatchOr
class Box:
    def __init__(self, x):
        self.x = x
for item in [None, 2, [1, 2, 3, 4], {'item': 99}, Box(7), 'other']:
    match item:
        case None:
            print('none')
        case 1 | 2 as value:
            print(value)
        case [head, *middle, tail]:
            print(head, middle, tail)
        case {'item': n} if n > 0:
            print(n)
        case Box(x=x):
            print(x)
        case _:
            print('other')
