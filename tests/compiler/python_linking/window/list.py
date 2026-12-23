from types import SimpleNamespace as props
from ziran.react import createElement


def zx_view():
    rows = []
    for index, name in enumerate(["one", "two", "three"]):
        rows.append(createElement("p", props(key=name), f"{index + 1}. {name} {index / 2:.2f}"))
    return createElement("window", props(title="list", w=320, h=200), createElement("div", props(padding=8), *rows))
