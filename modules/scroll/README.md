# Document scrolling

`scrollBy(pixels)` requests an immediate signed 32-bit integer-pixel scroll of
the application document. It returns false for invalid input or an unavailable
UI host, and true when the host accepts the request, including at a scroll limit.
The native host clamps its document offset; the browser uses immediate window
scrolling. Call it during a UI event or frame callback so the host refreshes
after dispatch, without a nested native render.

Importing this module selects the optional `scroll` host service on native,
Android and web. Native and Android providers require an application view.
Programs that do not import it carry no scrolling provider or UI dependency.
