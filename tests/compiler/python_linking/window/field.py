from types import SimpleNamespace as props
from ziran.react import createElement, createRoot, useState


def field():
    text, set_text = useState("Zoë")
    return createElement("div", props(),
        createElement("input", props(value=text, onChange=lambda event: set_text(event.target.value))),
        createElement("p", props(), text.upper() + " " + str(len(text))))


def zx_view():
    return createElement("window", props(title="field", w=320, h=200), createRoot(field))
