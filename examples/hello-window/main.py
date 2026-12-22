from types import SimpleNamespace as props

from ziran.react import createElement


def zx_view():
    return createElement(
        "window",
        props(title="hello", w=320, h=200, bg="#101010"),
        createElement(
            "div",
            props(padding=20),
            createElement("h1", props(color="#fff"), "hello world"),
        ),
    )
