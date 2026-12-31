// A base URL can resolve links but cannot grant an origin to a blank page.
async function readAreas(w) {
  try {
    console.log(w.localStorage.length);
  } catch (e) {
    console.log(e.name);
  }
  try {
    console.log(w.sessionStorage.length);
  } catch (e) {
    console.log(e.name);
  }
  const db = w.indexedDB;
  console.log(db.cmp(1, 2));
  try {
    db.open("denied", 0);
  } catch (e) {
    console.log(e.name);
  }
  try {
    db.open("denied");
  } catch (e) {
    console.log(e.name);
  }
  let reads = 0;
  try {
    db.deleteDatabase({
      toString() {
        reads++;
        return "denied";
      }
    });
  } catch (e) {
    console.log(reads, e.name);
  }
  const pending = db.databases();
  try {
    await pending;
  } catch (e) {
    console.log(pending instanceof w.Promise, e.name);
  }
  const url = w.URL.createObjectURL(
    new w.Blob(["self.onconnect=()=>{}"], { type: "text/javascript" })
  );
  try {
    new w.SharedWorker(url);
  } catch (e) {
    console.log(e.name);
  } finally {
    w.URL.revokeObjectURL(url);
  }
}

console.log(typeof Storage, typeof Storage.prototype.setItem);
await readAreas(globalThis);
const base = document.createElement("base");
base.href = "https://example.org/";
document.head.appendChild(base);
const frame = document.createElement("iframe");
document.body.appendChild(frame);
await readAreas(frame.contentWindow);
frame.srcdoc = "<p>local</p>";
await readAreas(frame.contentWindow);
