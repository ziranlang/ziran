// A base URL can resolve links but cannot grant an origin to a blank page.
function readAreas(w) {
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
}

console.log(typeof Storage, typeof Storage.prototype.setItem);
readAreas(globalThis);
const base = document.createElement("base");
base.href = "https://example.org/";
document.head.appendChild(base);
const frame = document.createElement("iframe");
document.body.appendChild(frame);
readAreas(frame.contentWindow);
frame.srcdoc = "<p>local</p>";
readAreas(frame.contentWindow);
