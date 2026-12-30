const set = sessionStorage.setItem;
console.log(set === Storage.prototype.setItem, set === sessionStorage.setItem);
set.call(sessionStorage, "receiver", "ok");
console.log(sessionStorage.getItem("receiver"));
sessionStorage.removeItem("receiver");
const a = document.createElement("div");
const b = document.createElement("span");
const append = a.appendChild;
console.log(append === b.appendChild, append === Node.prototype.appendChild);
append.call(b, a);
console.log(a.parentNode === b);
// Reading an own method must not invoke a getter further up the chain.
let reads = 0;
const own = { inspectReceiver() {} };
Object.defineProperty(Object.prototype, "inspectReceiver", {
  configurable: true,
  get() {
    reads++;
  }
});
const extracted = own.inspectReceiver;
delete Object.prototype.inspectReceiver;
console.log(typeof extracted, reads);
