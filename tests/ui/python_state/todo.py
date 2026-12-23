"""Lists, loops, a text field and decimals. Functions made in a loop share its variable."""
from types import SimpleNamespace as props

from ziran.react import createElement as h, createRoot, useState

FIRST = ["milk", "Straße"]


def button(label, press):
    return h("button", props(onClick=press), label)


def todo():
    text, set_text = useState("")
    rows, set_rows = useState(FIRST)
    said, set_said = useState("nothing")

    def add(event):
        if not text or len(rows) > 5:
            set_said("full" if text else "empty")
            return
        set_rows(rows + [text])
        set_text("")

    def late(event):
        made = []
        for name in rows:
            if name == "milk":
                continue
            made.append(name.upper())
            if len(made) == 3:
                break
        set_said(f"{len(made)} of {len(rows)}")

    buttons = [button(f"{at}", lambda event: set_said("row " + row))
               for at, row in enumerate(rows, 1) if at > 0 and not row == ""]
    parts = []
    for at, row in enumerate(rows):
        parts.append(h("p", props(key=str(at)), f"{at + 1}. {row} {at / 8:.2f} {at / 2:.1f} {(at - 1) / 3:.3f}"))
    for at in range(len(rows)):
        if at > 3:
            parts.append(h("p", None, "more"))
            break
    return h("div", props(),
             h("div", props(), button("add", add), button("late", late), *buttons),
             h("input", props(value=text, onChange=lambda event: set_text(event.target.value))),
             h("p", None, text.upper(), " ", text.lower(), " ", str(len(text)), " ", said), *parts)


def zx_view():
    return h("window", props(title="state", w=420, h=300), createRoot(todo))
