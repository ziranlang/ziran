const container = navigator.serviceWorker;

async function activate(url, scope) {
  const registration = await container.register(url, { scope });
  const worker = registration.installing;
  await new Promise((resolve) => {
    worker.onstatechange = () => {
      if (worker.state === "activated") {
        resolve();
      }
    };
  });
  return registration;
}

// Unregister while the replacement still has an unresolved install event.
const other = await activate("empty.js", "other/");
const found = new Promise((resolve) => {
  other.onupdatefound = resolve;
});
await container.register("pending.js", { scope: "other/" });
await found;
console.log(other.installing.state, await other.unregister(), await other.unregister());
const registration = await activate("worker.js", "./");
console.log(
  (await container.ready) === registration,
  container.controller === registration.active
);
console.log(
  registration.cookies instanceof CookieStoreManager,
  registration.navigationPreload instanceof NavigationPreloadManager
);
const channel = new MessageChannel();
const answer = new Promise((resolve) => {
  channel.port1.onmessage = (event) => resolve(event.data);
});
registration.active.postMessage("ping", [channel.port2]);
console.log(await answer);
channel.port1.close();
const response = await fetch("hello");
console.log(response.status, response.headers.get("x-by"), await response.text());
for (const path of ["cached", "through", "net"]) {
  console.log(await (await fetch(path)).text());
}
console.log(await (await fetch("post", { method: "POST", body: "data" })).text());
try {
  await fetch("bad");
} catch (error) {
  console.log(error.name);
}
console.log(
  await registration.unregister(),
  (await container.getRegistrations()).length
);
