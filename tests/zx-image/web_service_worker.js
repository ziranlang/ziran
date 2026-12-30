self.oninstall = (event) => {
  event.waitUntil(
    caches
      .open("v")
      .then((cache) => cache.put("cached", new Response("from the cache")))
  );
};
self.onactivate = (event) => event.waitUntil(clients.claim());
self.onmessage = (event) =>
  event.ports[0].postMessage(
    event.data +
      " " +
      event.source.type +
      " " +
      (self.serviceWorker.scriptURL === self.location.href)
  );
self.onfetch = (event) => {
  const request = event.request;
  switch (new URL(request.url).pathname) {
    case "/app/hello":
      event.respondWith(
        new Response("hello", { status: 201, headers: { "x-by": "worker" } })
      );
      break;
    case "/app/cached":
      event.respondWith(caches.match(request));
      break;
    case "/app/through":
      event.respondWith(
        fetch("net").then(
          async (response) => new Response("[" + (await response.text()) + "]")
        )
      );
      break;
    case "/app/post":
      event.respondWith(
        request.text().then((text) => new Response(request.method + " " + text))
      );
      break;
    case "/app/bad":
      event.respondWith(Response.error());
  }
};
