# Covers: stdlib.__future__
from __future__ import annotations
import __future__ as future

count: int = 3
items: list[Missing]


class Node:
    label: str = 'root'
    children: list[Node]

    def link(self, child: Node) -> Node:
        return child


def capture(fn):
    print(fn.__annotations__['value'])
    return fn


@capture
def lookup(value: Node | None, /, *args: int, limit: int = 1, **kw: str) -> dict[str, Node]:
    local: Missing
    return {'root': value}


print(annotations is future.annotations, annotations.compiler_flag == future.CO_FUTURE_ANNOTATIONS)
print(future.__all__, annotations, repr(future.division))
for name in future.all_feature_names:
    feature = getattr(future, name)
    print(name, feature.compiler_flag, feature.getOptionalRelease(), feature.getMandatoryRelease())
print(__annotations__, count)
print(Node.__annotations__, Node().label, Node.link.__annotations__)
print(lookup.__annotations__, lookup(Node())['root'].label)
