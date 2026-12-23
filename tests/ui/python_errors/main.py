"""One button for each way in which a handler can end a program."""
import sys
from types import SimpleNamespace as props

from ziran.react import createElement as h, createRoot, useState


class Own(ValueError):
    pass


class Odd(Exception):
    def __str__(self):
        raise KeyError("inside")


def errors():
    count, set_count = useState(0)

    def value(event):
        raise ValueError(f"no {count}")

    def own(event):
        raise Own("mine", 2)

    def odd(event):
        raise Odd(1)

    def index(event):
        set_count([][count])

    def leave(event):
        try:
            sys.exit(3)
        finally:
            print("bye")

    def button(label, press):
        return h("button", props(onClick=press, style=props(width=60, height=30)), label)

    return h("div", props(style=props(display="flex")), button("value", value), button("own", own),
             button("odd", odd), button("index", index), button("leave", leave))


def zx_view():
    return h("window", props(title="errors", w=420, h=100), createRoot(errors))
