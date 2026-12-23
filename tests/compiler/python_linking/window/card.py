"""Cards."""
from types import SimpleNamespace as props

from ziran.react import createElement as h, Fragment

TITLE = "Café 😀"
base = props(color="#fff")


def card(title, body):
    head = h("h2", base, title)
    return h("div", props(padding=20), head, body, h("p", None, "a"), h("p", None, 7))


def zx_view():
    pass
    return h("window", props(title=TITLE, w=320, h=200), card("one", "x"), card(TITLE, 2))
