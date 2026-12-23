"""State, handlers, whole numbers beyond 2**53, texts and branches."""
from types import SimpleNamespace as props

from ziran.react import createElement as h, createRoot, useState

LIMIT = 3


def row(name, value):
    return h("p", None, name, " ", value)


def button(label, press):
    return h("button", props(onClick=press), label)


def state():
    count, set_count = useState(0)
    big, set_big = useState(9007199254740990)
    name, set_name = useState("Zoë")
    after = count + 1

    def grow(event):
        set_big(big * 3 + 1 if big > 5 else 7)
        if name == "Zoë!":
            set_name("x" + name)
        elif not count == LIMIT:
            set_name(name + "!")
        else:
            pass

    if count >= 5:
        return h("p", None, "done " + str(big))
    return h("div", props(),
             button("up", lambda event: set_count(after)),
             button("down", lambda event: set_count(count - 1)),
             button("grow", grow),
             button("zero", lambda event: set_count(count * 0)),
             row(f"count {count}", big), row(name, "many" if count > 1 else None),
             row("next", f"{after}{name}{count * -7}" if False else f"{after} {name} {0 - count * 7}"))


def zx_view():
    return h("window", props(title="state", w=420, h=300), createRoot(state))
