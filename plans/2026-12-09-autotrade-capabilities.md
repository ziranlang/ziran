# Autotrade capabilities: server, websockets, candlesticks, async TypeScript

Owner request (via `claude-autotrade-session-4`): give Ziran the runtime
capabilities an Autotrade port needs: an HTTP server and WebSocket support in
C, a financial chart, and TypeScript async/await, optional chaining, spreads
and try/catch/finally. Kanban lane: `codex-ziran-autotrade-capabilities`.

## Plan

1. `modules/server` (service `server`): C99 HTTP server over non-blocking
   POSIX sockets (listen, poll, route, respond) plus WebSocket accept/upgrade,
   text/binary frames, ping/pong and close. Poll model like the http client.
   No web provider: the CLI fails a browser build explicitly.
2. `modules/websocket` (service `websocket`): WebSocket client through
   libcurl's WebSocket API (ws:// and wss://), connect/poll/send/close.
   Browser provider uses the standard WebSocket API. No Android provider yet:
   an Android build that binds it fails explicitly.
3. `modules/charts` candlestick chart in C: `charts.candles` native builds the
   SVG element tree (OHLC bodies and wicks, optional volume bars, price and
   time axes); `candles.ts` is the thin typed entry.
4. Compiler/runtime: async functions with await (fiber tasks on native, an
   explicit failure for pending awaits on hosts without suspension), optional
   chaining (`?.`, `?.[`, `?.(` with chain short-circuit), array/object/call
   spreads, and try/catch/finally with throw. `docs/typescript.md` updated.

## Status

- [x] modules/server (staged, compiles clean)
- [x] modules/websocket (staged, compiles clean)
- [x] charts candlestick series committed and pushed to ziran/charts master as
      38c3e58b807acdfe9e53abb65fda7e1fc0917e2c plus the clang-format follow-up
      df8623bf229754041fb42a9d8ea3d16119c5358a on top of 20da942 (Habits theme
      fix); hashes sent to the ziran and Tao coordinators for SDK4
- [x] await and async functions on native (root 91a7c04 lineage carries
      the compiler/runtime; a820626 kept non-async web builds building while
      the web admission gate was in place)
- [x] optional chaining
- [x] spreads
- [x] try/catch/finally
- [x] docs, READMEs staged in the verification tree
- [x] verify: C harness over the live server+websocket services passes all 14
      checks (listen, HTTP request/respond/body, ws connect/accept/open,
      server text+binary send, close, text+binary echo, server saw close,
      listener close); fixed en route: websocket libcurl 8.11+ version gate,
      server request-header double free, single-frame ws payload length
- [x] finish verification on the staged tree: probes 13 pass and neg1-6 fail
      with the right diagnostics; C harness 14/14; make check exit 0; coverage
      typescript 63/78 with the 15 documented unsupported features; changed C
      and TS files clean under tools/format.py --check (modules formatted in
      the staging tree; the charts head carries the formatting fix)
- [x] root commit A landed and pushed: compiler/runtime async + optional
      chaining + spreads + try/catch/finally (91a7c04 lineage through
      170f160 and a820626)
- [x] modules/server pushed to git.waozi.xyz/ziran/server master 354be9d
      (source audit 2026-12-10, tools/audit-security --require-reviewed
      pass) and modules/websocket pushed to git.waozi.xyz/ziran/websocket
      master 56b9869 (source audit 2026-12-10, require-reviewed pass)
- [ ] web async: TS-interpreter scheduler verified in scratch (13 probes
      match native output in headless Chromium; task start order follows
      JS microtask order, the native pump order differs only in multi-task
      interleaving) - landing next, docs/typescript.md refresh with it
- [ ] charts parent pointer bump in the ziran root (part of commit B) and
      kanban lane done
