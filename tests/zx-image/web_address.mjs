// A page whose host gives it an address: what follows from its origin.
console.log(isSecureContext, location.href, origin, document.baseURI);
console.log(new Request("?v=1").url, new URL("b", location).pathname);
const frame = document.createElement("iframe");
document.body.append(frame);
const child = frame.contentWindow;
console.log(child.location.href, child.origin === origin);
const cache = await caches.open("one");
await cache.put("?v=1", new Response("saved"));
console.log(await (await cache.match(`${location.href}?v=1`)).text());
localStorage.setItem("shared", "local");
sessionStorage.setItem("shared", "session");
console.log(
  child.localStorage.getItem("shared"),
  child.sessionStorage.getItem("shared"),
  child.localStorage !== localStorage
);
