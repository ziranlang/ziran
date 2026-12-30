const store = window.cookieStore;
print(await store.set("probe", "pear"), JSON.stringify(await store.get("probe")));
await store.set({ name: "probe", value: "other", path: "/x/" });
await store.set({ name: "probe", value: "own", sameSite: "none", partitioned: true });
print(JSON.stringify(await store.getAll("probe")), document.cookie);
for (const wrong of [
  () => store.set({ name: "a;b", value: "x" }),
  () => store.set("", "a=b"),
  () => store.set({ name: "a", value: "b", path: "q" }),
  () => store.get({}),
  () => store.set({ name: "a", value: "b", domain: "other.org" })
]) {
  await wrong().catch((error) => print(error.name));
}
await store.delete("probe");
await store.delete({ name: "probe", partitioned: true });
print((await store.getAll()).length);
await new Promise((resolve) => setTimeout(resolve, 100));
const changes = [];
store.onchange = ({ type, changed, deleted }) =>
  changes.push(
    type,
    ...changed.map(({ name, value }) => name + value),
    ...deleted.map(({ name }) => name)
  );
for (const text of ["z=1", "z=1", "z=;max-age=0"]) {
  document.cookie = text;
  await new Promise((resolve) => setTimeout(resolve, 60));
}
print(changes.join());

const cache = await caches.open("notes");
const address = "https://example.test/a?b";
for (const init of [{ headers: { Vary: "*" } }, { status: 206 }]) {
  await cache.put(address, new Response("x", init)).catch((error) => print(error.name));
}
await cache.put(address, new Response("first", { headers: { vary: "q", q: "1" } }));
const found = await cache.match("https://example.test/a", { ignoreSearch: true });
print(found.type, found.status, found.headers.get("q"), await found.text());
print(await cache.match(new Request(address, { headers: { q: "2" } })));
await cache.put(address, new Response("second"));
print(await (await caches.match(address)).text(), (await cache.keys()).length);
print(
  (await cache.keys())[0].url,
  await caches.has("notes"),
  await caches.delete("notes")
);
print(await caches.keys().then((names) => names.length), await cache.delete(address));
