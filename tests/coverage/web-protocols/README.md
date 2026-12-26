# Native protocol interoperability

Run `uv run tests/coverage/web-protocols/run.py` at the SDK root. Requires
Python 3.11+, OpenSSL, a C99 compiler, pkg-config and libcurl with HTTP/2,
HTTP/3 and WebSockets. The project desktop also provides the headers in Nix
and a shared system libcurl. The test creates ephemeral loopback listeners
and a temporary self-signed localhost certificate, with no trust-store edits.

The probe calls the same native setup functions as both providers. It selects
each protocol explicitly and checks the negotiated version and peer response.
HTTP/3 and QUIC share one transfer. TLS rejection covers an unknown issuer
and a trusted certificate with a mismatched hostname. Cookie isolation,
manual redirect handling, conditional ETag revalidation, HTTP proxy request
form and direct loopback bypass test the module policies. The SSE case feeds
one byte at a time, including split UTF-8 and CRLF, and checks two events.
WebSocket uses an independent echo server and checks text, binary and normal
close. These 12 scenarios measure native interoperability only.

Run `python3 modules/http/local.test.py` and `python3 modules/websocket/lan.test.py`
separately to exercise the ZX service paths on Linux.
