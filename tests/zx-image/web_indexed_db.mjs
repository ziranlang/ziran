const done = (request) =>
  new Promise((resolve, reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
const ends = (tx) =>
  new Promise((resolve) => {
    tx.oncomplete = () => resolve("complete");
    tx.onabort = () => resolve("abort " + (tx.error?.name ?? ""));
  });
const title = "web-indexed-db-test";
const opening = indexedDB.open(title, 2);
opening.onupgradeneeded = (event) => {
  print(event.oldVersion, event.newVersion, opening.transaction.mode);
  const books = opening.result.createObjectStore("books", {
    keyPath: "id",
    autoIncrement: true
  });
  books.createIndex("author", "author");
  books.createIndex("tags", "tags", { multiEntry: true });
  books.createIndex("title", "title", { unique: true });
  opening.result.createObjectStore("notes");
};
const db = await done(opening);
print(db.version, [...db.objectStoreNames].join());

let tx = db.transaction("books", "readwrite");
let books = tx.objectStore("books");
for (const [name, author, ...tags] of [
  ["Emma", "Austen", "novel", "classic"],
  ["Persuasion", "Austen", "novel"],
  ["Walden", "Thoreau", "essay", "classic"]
]) {
  books.add({ title: name, author, tags });
}
print(await ends(tx));

tx = db.transaction("books");
books = tx.objectStore("books");
print(await done(books.count()), (await done(books.get(2))).title);
print((await done(books.index("tags").getAllKeys("classic"))).join());
print(
  (await done(books.index("author").getAll("Austen"))).map((book) => book.title).join()
);
print((await done(books.getAll(IDBKeyRange.lowerBound(1, true), 1)))[0].title);
const seen = [];
await new Promise((resolve) => {
  books.index("author").openCursor(null, "prevunique").onsuccess = ({ target }) => {
    const cursor = target.result;
    if (!cursor) {
      resolve();
      return;
    }
    seen.push(cursor.key + ":" + cursor.value.title);
    cursor.continue();
  };
});
print(seen.join(" "));

tx = db.transaction("books", "readwrite");
books = tx.objectStore("books");
books.delete(1);
books.add({ title: "Walden" });
print(await ends(tx), await done(db.transaction("books").objectStore("books").count()));

tx = db.transaction("books", "readwrite");
const failing = tx.objectStore("books").add({ title: "Walden" });
failing.onerror = (event) => {
  print(event.type, failing.error.name);
  event.preventDefault();
};
print(await ends(tx));

const notes = db.transaction("notes", "readwrite").objectStore("notes");
for (const key of ["b", 2, [1], new Date(5), new Uint8Array([1]), 1, "a"]) {
  notes.put(typeof key, key);
}
const keys = await done(notes.getAllKeys());
print(keys.map((key) => Object.prototype.toString.call(key).slice(8, -1)).join());
print(indexedDB.cmp([1, "a"], [1, "b"]), IDBKeyRange.bound(1, 3).includes(3));
for (const action of [
  () => notes.put(1, {}),
  () => notes.index("none"),
  () => db.transaction("none"),
  () => db.createObjectStore("x")
]) {
  try {
    action();
  } catch (error) {
    print(error.name);
  }
}
const next = indexedDB.open(title, 3);
next.onblocked = () => {
  print("blocked");
  db.close();
};
const later = await done(next);
print(later.version, (await indexedDB.databases()).length);
later.close();
await done(indexedDB.deleteDatabase(title));
print((await indexedDB.databases()).length);

// The promise jobs of a listener run before the next listener.
{
  const open = indexedDB.open("order");
  const db = await new Promise((resolve) => {
    open.onupgradeneeded = () => open.result.createObjectStore("s");
    open.onsuccess = () => resolve(open.result);
  });
  const order = [];
  const tx = db.transaction("s", "readwrite");
  tx.addEventListener("complete", () =>
    Promise.resolve().then(() => order.push("job"))
  );
  await new Promise((resolve) => {
    tx.oncomplete = () => {
      order.push("handler");
      setTimeout(resolve);
    };
    tx.objectStore("s").put(1, 1);
  });
  console.log(order.join());
  db.close();
}
