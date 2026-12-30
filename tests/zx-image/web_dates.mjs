// Dates that a program gives to the browser's own interfaces and gets back.
const t = (n, f) => {
  try {
    console.log(n, f());
  } catch (e) {
    console.log(n, e.name, e.message);
  }
};
const d = new Date(5);
const i = document.createElement("input");
i.type = "date";
t("set", () => ((i.valueAsDate = new Date(0)), i.value));
t("get", () =>
  [
    i.valueAsDate instanceof Date,
    i.valueAsDate.getTime(),
    i.valueAsDate.constructor === Date
  ].join()
);
d.setTime(7);
t("clone", () => {
  const c = structuredClone({ d });
  return [c.d instanceof Date, c.d.getTime()].join();
});
t("cmp", () =>
  [
    indexedDB.cmp(new Date(5), new Date(6)),
    indexedDB.cmp(d, new Date(7)),
    indexedDB.cmp([d], [new Date(7)])
  ].join()
);
class Day extends Date {
  next() {
    return new Day(this.getTime() + 1);
  }
}
const y = new Day(9).next();
y.setMonth(3);
t("own", () =>
  [
    y instanceof Day,
    y instanceof Date,
    Object.prototype.toString.call(y),
    y.getMonth(),
    Object.keys(y).length,
    JSON.stringify({ d }),
    String(new Date(NaN))
  ].join()
);
const ch = new MessageChannel();
ch.port1.onmessage = (e) => {
  t("port", () => [e.data.d instanceof Date, e.data.d.getTime()].join());
  ch.port1.close();
};
ch.port2.postMessage({ d });
const open = indexedDB.open("x", 1);
open.onupgradeneeded = () => open.result.createObjectStore("s");
open.onsuccess = () => {
  const store = open.result.transaction("s", "readwrite").objectStore("s");
  store.put({ d, list: [d] }, "k");
  const got = store.get("k");
  got.onsuccess = () =>
    t("stored", () =>
      [
        got.result.d instanceof Date,
        got.result.d.getTime(),
        got.result.list[0] instanceof Date,
        got.result.d.toISOString()
      ].join()
    );
};
