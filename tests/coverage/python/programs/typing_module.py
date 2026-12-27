# Covers: stdlib.typing stdlib.abc.abstractmethod stdlib.typing.AbstractSet stdlib.typing.Annotated stdlib.typing.Any stdlib.typing.AnyStr stdlib.typing.Awaitable stdlib.typing.Callable stdlib.typing.ContextManager stdlib.typing.DefaultDict stdlib.typing.Deque stdlib.typing.Dict stdlib.typing.Generator stdlib.typing.Generic stdlib.typing.Iterable stdlib.typing.Iterator stdlib.typing.Literal stdlib.typing.Mapping stdlib.typing.NotRequired stdlib.typing.Optional stdlib.typing.OrderedDict stdlib.typing.Protocol stdlib.typing.Required stdlib.typing.Sequence stdlib.typing.SupportsAbs stdlib.typing.SupportsFloat stdlib.typing.SupportsIndex stdlib.typing.SupportsInt stdlib.typing.TYPE_CHECKING stdlib.typing.Text stdlib.typing.Tuple stdlib.typing.Union stdlib.typing.final stdlib.typing.overload
# Calls: stdlib.typing.Counter stdlib.typing.ForwardRef stdlib.typing.List stdlib.typing.NamedTuple stdlib.typing.NewType stdlib.typing.TypeVar stdlib.typing.TypedDict stdlib.typing.assert_never stdlib.typing.cast stdlib.typing.get_args stdlib.typing.get_origin stdlib.typing.get_overloads stdlib.typing.get_protocol_members stdlib.typing.get_type_hints stdlib.typing.is_protocol stdlib.typing.is_typeddict stdlib.typing.runtime_checkable
from typing import NamedTuple, TypedDict, Protocol, runtime_checkable, overload, Callable, Iterable, Iterator, Sequence, Mapping, Generic, TypeVar, Optional, Union, Any, List, Dict, Tuple, Deque, DefaultDict, Counter, OrderedDict, Required, NotRequired, ReadOnly, Annotated, Literal
import typing
def t(n, f):
    try: r = f(); print(n, r, type(r).__name__)
    except Exception as e: print(n, type(e).__name__, e)
class P(NamedTuple):
    """A point."""
    x: int
    y: int = 2
    def dist(self): return (self.x ** 2 + self.y ** 2) ** .5
    @property
    def swapped(self): return P(self.y, self.x)
    @classmethod
    def origin(cls): return cls(0, 0)
    def __add__(self, o): return P(self.x + o.x, self.y + o.y)
    def __str__(self): return f'<{self.x},{self.y}>'
p = P(3, 4)
t('p', lambda: (p, str(p), p.dist(), p.swapped, P.origin(), p + p, P(1), P._fields, P._field_defaults, P.__doc__, P.__annotations__, p == (3, 4), isinstance(p, tuple), P.__name__, P.__mro__))
t('p1', lambda: P()); t('p2', lambda: P(1, 2, 3)); t('p3', lambda: p._replace(x=9)); t('p4', lambda: (hash(p) == hash((3, 4)), {p: 1}[(3, 4)], sorted([P(2, 1), P(1, 5)])))
class E(NamedTuple('Base', [('a', int), ('b', str)])):
    def both(self): return f'{self.a}{self.b}'
t('e', lambda: (E(1, 'z'), E(1, 'z').both(), E.__mro__[1]))
Q = NamedTuple('Q', [('name', str), ('id', int)])
t('q', lambda: (Q('a', 1), Q(id=2, name='b'), Q.__annotations__))
def bad():
    class B(NamedTuple):
        a: int = 1
        b: int
t('bad', bad)
def bad2():
    class B(NamedTuple):
        a: int
        def _asdict(self): return 1
t('bad2', bad2)
T = TypeVar('T')
class G(NamedTuple, Generic[T]):
    v: T
t('g', lambda: (G(1), G[int](5), G.__parameters__))
def m(v):
    match v:
        case P(x=0): return 'zero'
        case P(x, y): return x + y
        case _: return None
t('m', lambda: (m(P(0, 1)), m(P(2, 1)), m((1, 2))))
class Movie(TypedDict):
    title: str
    year: NotRequired[int]
class Big(Movie, total=False):
    stars: int
    id: Required[int]
mv: Movie = {'title': 'a'}
t('td', lambda: (Movie(title='x', year=1), type(Movie(title='x')), Movie.__required_keys__, Movie.__optional_keys__, Movie.__total__, Big.__total__, sorted(Big.__required_keys__), sorted(Big.__optional_keys__), list(Big.__annotations__), Movie.__name__, mv))
t('td2', lambda: isinstance({}, Movie)); t('td3', lambda: (typing.is_typeddict(Movie), typing.is_typeddict(dict)))
U = TypedDict('U', {'a': int, 'b-c': str}); t('td4', lambda: (U(a=1), U.__annotations__))
@runtime_checkable
class Closer(Protocol):
    def close(self) -> None: ...
class Named(Protocol):
    name: str
@runtime_checkable
class HasName(Protocol):
    name: str
    def go(self): ...
class F:
    def close(self): return 'closed'
class N:
    def __init__(self): self.name = 'n'
    def go(self): pass
class Impl(Closer): pass
t('pr', lambda: (isinstance(F(), Closer), isinstance(1, Closer), issubclass(F, Closer), issubclass(int, Closer), isinstance(N(), HasName), isinstance(F(), HasName), isinstance(Impl(), Closer), Impl().close()))
t('pr1', lambda: Closer()); t('pr2', lambda: isinstance(1, Named)); t('pr3', lambda: issubclass(N, HasName)); t('pr4', lambda: runtime_checkable(int))
t('pr5', lambda: (typing.is_protocol(Closer), typing.is_protocol(Impl), sorted(typing.get_protocol_members(HasName))))
class Stack(Protocol[T]):
    def push(self, x: T) -> None: ...
class LS(Stack[int]):
    def push(self, x): return x
t('pr6', lambda: (LS().push(3), Stack[int], Stack.__parameters__))
from abc import abstractmethod
class Ab(Protocol):
    @abstractmethod
    def f(self): ...
class Ab2(Ab): pass
class Ab3(Ab):
    def f(self): return 7
t('pr7', lambda: Ab2()); t('pr8', lambda: Ab3().f())
t('su', lambda: (isinstance(1, typing.SupportsInt), isinstance('a', typing.SupportsInt), isinstance(1.5, typing.SupportsFloat), isinstance(1, typing.SupportsIndex), isinstance('a', typing.SupportsIndex), isinstance(-1, typing.SupportsAbs)))
@overload
def ov(x: int) -> int: ...
@overload
def ov(x: str) -> str: ...
def ov(x): return x * 2
t('ov', lambda: (ov(1), ov('a'), len(typing.get_overloads(ov))))
@overload
def ov2(x: int) -> int: ...
t('ov2', lambda: ov2(1))
t('r', lambda: [Callable[[int, str], bool], Callable[..., int], Callable[[], None], Iterable[int], Sequence[str], Mapping[str, int], Tuple[int, ...], Tuple[()], Optional[int], Union[int, str, None], List['Node'], Dict[str, List[int]], Any, Iterable, List, Callable])
t('r2', lambda: [Deque[int], DefaultDict[str, int], Counter[str], OrderedDict[str, int], Annotated[int, 3], Literal[1, 'a'], typing.Generator[int, None, str], typing.AbstractSet[int], typing.Awaitable[int], typing.AnyStr, typing.ContextManager[int] is not None])
t('ga', lambda: [typing.get_args(Callable[[int], str]), typing.get_args(Callable[..., str]), typing.get_origin(Callable[[int], str]), typing.get_origin(List[int]), typing.get_origin(Sequence[int]), typing.get_origin(Union[int, str]), typing.get_args(Dict[str, int])])
t('sub', lambda: (List[T][int], Dict[str, T][int], Callable[[T], T][int], Optional[T][str]))
t('n1', lambda: List[int, str]); t('n2', lambda: Dict[int]); t('n3', lambda: Iterable[int, str]); t('n4', lambda: List()); t('n5', lambda: Counter('aab')); t('n6', lambda: Callable[int])
t('i', lambda: (isinstance([], List), isinstance([], Sequence), isinstance('a', Iterable), isinstance({}, Mapping), isinstance(1, Iterable), issubclass(list, Sequence), isinstance(len, Callable)))
t('i2', lambda: isinstance([], List[int])); t('i3', lambda: isinstance(1, Union[int, str])); t('i4', lambda: isinstance(None, Optional[int]))
class Node:
    left: Optional['Node']
    kids: List['Node']
    n: int
t('h', lambda: typing.get_type_hints(Node))
def fn(a: int, b: 'str' = 'x', *c: float) -> List[int]: pass
t('h2', lambda: typing.get_type_hints(fn))
class Bag(Sequence[int]):
    def __getitem__(self, i): return [1, 2, 3][i]
    def __len__(self): return 3
t('b', lambda: (list(Bag()), 2 in Bag(), Bag().index(3), isinstance(Bag(), Sequence), Bag.__orig_bases__))
class My(Dict[str, int]):
    def total(self): return sum(self.values())
t('b2', lambda: (My(a=1, b=2).total(), isinstance(My(), dict)))
class It(Iterator[int]):
    def __init__(self): self.n = 0
    def __next__(self):
        self.n += 1
        if self.n > 3: raise StopIteration
        return self.n
t('b3', lambda: list(It()))
t('nv', lambda: typing.assert_never(1)); t('fr', lambda: (typing.ForwardRef('A'), typing.ForwardRef('A') == typing.ForwardRef('A'), typing.Text is str))
UserId = typing.NewType('UserId', int); t('nt', lambda: (UserId(5), UserId.__supertype__, UserId.__name__))
@typing.final
class Fin: pass
t('fin', lambda: (Fin.__final__, typing.cast(int, 'a'), typing.TYPE_CHECKING))
print(typing.Text(23), typing.Text(b'hello', 'ascii'))
