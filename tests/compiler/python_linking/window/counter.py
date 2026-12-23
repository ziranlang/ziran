from types import SimpleNamespace as props
from ziran.react import createElement, createRoot, useState


def counter():
    count, set_count = useState(0)
    return createElement("button", props(onClick=lambda event: set_count(count + 1)), f"Count {count}")


def zx_view():
    return createElement("window", props(title="counter", w=320, h=200), createElement("div", props(), createRoot(counter)))
