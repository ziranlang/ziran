import { print } from "ziran";

export function main() {
  const Rect = window.DOMRect,
    ReadOnly = window.DOMRectReadOnly;
  function show(...values) {
    print(values.join("|"));
  }
  function geometry(r) {
    show(r.x, r.y, r.width, r.height, r.top, r.right, r.bottom, r.left);
  }
  show(typeof Rect, typeof ReadOnly);
  const a = new Rect(),
    b = new ReadOnly(5, 8, -10, -2.5);
  show(
    a instanceof Rect,
    a instanceof ReadOnly,
    b instanceof Rect,
    b instanceof ReadOnly
  );
  show(a.constructor === Rect, b.constructor === ReadOnly, String(a), String(b));
  show(
    Object.getPrototypeOf(Rect) === ReadOnly,
    Object.getPrototypeOf(Rect.prototype) === ReadOnly.prototype
  );
  geometry(a);
  geometry(b);
  a.x = "4.5";
  a.y = -3;
  a.width = -8;
  a.height = 5;
  geometry(a);
  show(Object.keys(a).length, JSON.stringify(a.toJSON()), JSON.stringify(b));
  const copy = Rect.fromRect(b);
  copy.width = 12;
  geometry(copy);
  geometry(b);
  const fixed = ReadOnly.fromRect({ x: "1", height: true });
  show(copy instanceof Rect, fixed instanceof ReadOnly, fixed instanceof Rect);
  geometry(fixed);
  geometry(new Rect(undefined, null, "2", true));
  geometry(Rect.fromRect(null));
  geometry(new Rect(1, 2, NaN, Infinity));
  for (const [proto, key] of [
    [Rect.prototype, "x"],
    [ReadOnly.prototype, "x"],
    [ReadOnly.prototype, "right"]
  ]) {
    const d = Object.getOwnPropertyDescriptor(proto, key);
    show(key, typeof d.get, typeof d.set, d.enumerable, d.configurable);
  }
  try {
    b.x = 10;
  } catch {}
  try {
    a.top = 100;
  } catch {}
  show(b.x, a.top);
  try {
    Rect.fromRect(1);
  } catch (e) {
    show("dictionary", e.name);
  }
  try {
    ReadOnly.prototype.toJSON.call({});
  } catch (e) {
    show("receiver", e.name);
  }
  show(Rect.name, ReadOnly.name, Rect.length, Rect.fromRect.name, Rect.fromRect.length);
  try {
    Rect();
    show("called");
  } catch (e) {
    show("call", e.name);
  }
  try {
    new Rect.fromRect();
    show("constructed");
  } catch (e) {
    show("static", e.name);
  }
  try {
    new Rect(1n);
    show("bigint");
  } catch (e) {
    show("bigint", e.name);
  }
  const order = [];
  const init = {};
  for (const key of ["x", "y", "width", "height"]) {
    Object.defineProperty(init, key, {
      get() {
        order.push(key);
        return order.length;
      }
    });
  }
  geometry(Rect.fromRect(init));
  show(order.join(","));
  const el = document.createElement("div");
  el.style.cssText = "position:absolute;left:15px;top:20px;width:30px;height:40px";
  document.body.append(el);
  const box = el.getBoundingClientRect(),
    list = el.getClientRects();
  show(
    box instanceof Rect,
    box instanceof ReadOnly,
    list.length,
    list[0] instanceof Rect,
    list[0] === list.item(0),
    list.item(1) === null,
    box !== list[0]
  );
  show(
    list instanceof window.DOMRectList,
    Array.isArray(list),
    Array.from(list)[0] === list[0]
  );
  geometry(box);
  geometry(list[0]);
  box.x = -1;
  list[0].height = 7;
  show(box.right, list[0].bottom, el.getBoundingClientRect().right);
  el.style.width = "80px";
  show(box.width, list[0].width, el.getBoundingClientRect().width);
  el.style.display = "none";
  show(el.getBoundingClientRect() instanceof Rect, el.getClientRects().length);
  geometry(el.getBoundingClientRect());

  const sample = document.createElement("div");
  sample.style.cssText =
    "position:absolute;left:50px;top:60px;font:16px/24px Arial;transform:translate(10px, 5px)";
  sample.textContent = "ABC";
  document.body.append(sample);
  const range = document.createRange();
  range.selectNodeContents(sample);
  const run = range.getClientRects()[0];
  show(
    Math.round(run.left),
    Math.round(run.top),
    Math.round(run.width),
    Math.round(run.height)
  );
  const point = document.caretPositionFromPoint(run.right - 1, run.top + 8);
  show(
    point.offsetNode === sample.firstChild,
    point.offset,
    Math.round(point.getClientRect().left)
  );
  sample.textContent = "A😀B";
  range.setStart(sample.firstChild, 3);
  range.collapse(true);
  const edge = range.getBoundingClientRect();
  show(
    document.caretPositionFromPoint(edge.left + 1, edge.top + 8).offset,
    Math.round(edge.width)
  );
  sample.style.cssText =
    "position:absolute;left:20px;top:30px;font:20px/28px Arial;width:65px;text-align:center";
  sample.innerHTML = "<span>Wi Wi Wi Wi Wi</span>";
  const span = sample.firstChild;
  range.selectNode(span);
  const union = span.getBoundingClientRect();
  show(
    span.getClientRects().length,
    range.getClientRects().length,
    Math.round(union.x),
    Math.round(union.y),
    Math.round(union.width),
    Math.round(union.height)
  );
  sample.style.cssText =
    "position:absolute;left:20px;top:30px;font:20px/28px Arial;width:200px;direction:rtl";
  sample.textContent = "אבג";
  range.selectNodeContents(sample.firstChild);
  const rtl = range.getBoundingClientRect();
  show(
    Math.round(rtl.left),
    Math.round(rtl.right),
    document.caretPositionFromPoint(rtl.left + 1, rtl.top + 8).offset,
    document.caretPositionFromPoint(rtl.right - 1, rtl.top + 8).offset
  );
  range.setStart(sample.firstChild, 1);
  range.collapse(true);
  show(Math.round(range.getBoundingClientRect().left));
  sample.style.display = "none";
  show(range.getClientRects().length, range.getBoundingClientRect().width);
}
