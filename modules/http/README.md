# HTTP text

Import `start`, `poll` and `cancel` from `modules/http/text`. This optional module
transfers UTF-8 request and response bodies without blocking the application on
network IO. It has no UI or account dependency.

```ts
import {start, poll, cancel} from "../../modules/http/text";

const request = start({
  url:"https://api.waozi.xyz/health",
  method:"GET", headers:[], body:"",
  timeout:10000, maxBytes:65536,
});
// Keep the ID when state is "started". Poll it on subsequent application ticks;
// handle "pending", "done" (status/body), or "error" (error code).
// cancel(id) releases a request when its owner no longer needs it.
```

Timeouts are milliseconds, from 1 to 120,000. Response limits are bytes after
HTTP content decoding, from 1 to 5,242,880. Request bodies are at most 1,048,576
UTF-8 bytes. Invalid UTF-8 responses fail with `utf8`; embedded NULs and Unicode
remain intact. There are at most eight outstanding requests, including completed
requests whose results have not yet been polled. Polling a terminal result or
cancelling consumes its ID. IDs are not reused within a host instance.

The supported methods are GET, POST, PUT, DELETE, HEAD and OPTIONS. GET and HEAD
require empty bodies. Header names and values are checked before dispatch;
transport-owned headers, URL credentials and fragments are rejected. Supply
`Content-Type: application/json` explicitly for JSON. Status codes, including
401 and 500, are ordinary `done` results. The module performs no authentication,
retries, redirects, account selection or persistence. HTTPS uses the platform's
certificate verification.

Native builds link libcurl only when the image binds this service. Install its
development package with pkg-config metadata and asynchronous DNS support. The
multi interface advances transfers on `poll`, so the application must keep
polling while requests are active. Android uses an optional Java provider with
bounded workers; its class and INTERNET permission enter the APK only when the
service is present. Browsers use fetch and AbortController with credentials and
caching disabled. Browser CORS rules still apply, and inaccessible redirects
produce `network` errors. Hosts release outstanding work when disposed.

Other errors are `request`, `capacity`, `unknown`, `size`, `timeout`, `network`,
`unavailable` and `protocol`. A host without this service returns `unavailable`;
the CLI rejects a target build if it cannot find the requested provider.

The same wrapper can be compiled to `http.zx` with its structural `.zx.d.ts`
interface and imported without its TypeScript implementation. Service bindings
remain in the image and are preserved during linking.
