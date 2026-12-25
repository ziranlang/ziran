import { print } from "ziran";

export function main() {
  const RangeClass = window.Range;
  const fresh = new RangeClass();
  document.addEventListener("selectionchange", (event) =>
    print([event.type, event.target === document, event.bubbles].join("|"))
  );
  const host = document.createElement("div");
  document.body.append(host);
  host.innerHTML = "<b>A😀B</b><i>cd</i><u>ef</u>";
  const x = host.firstChild.firstChild,
    y = host.lastChild.firstChild;
  const s = window.getSelection(),
    r = document.createRange();
  print(
    [
      s === document.getSelection(),
      s instanceof window.Selection,
      s.type,
      s.rangeCount,
      s.anchorNode === null,
      s.isCollapsed
    ].join("|")
  );
  print(
    [
      r instanceof window.Range,
      r instanceof window.AbstractRange,
      r.startContainer === document,
      r.collapsed,
      fresh.endContainer === document
    ].join("|")
  );
  r.setStart(x, 1);
  r.setEnd(y, 1);
  s.addRange(r);
  print(
    [
      s.getRangeAt(0) === r,
      r.commonAncestorContainer === host,
      r.toString(),
      s.toString(),
      s.direction,
      s.type
    ].join("|")
  );
  const copy = r.cloneRange();
  copy.collapse(true);
  print(
    [
      copy.collapsed,
      r.compareBoundaryPoints(window.Range.START_TO_END, copy),
      r.comparePoint(host, 0),
      r.isPointInRange(host, 1),
      r.intersectsNode(host.children[1]),
      s.containsNode(host.children[1])
    ].join("|")
  );
  s.setBaseAndExtent(y, 1, x, 3);
  print([s.direction, s.anchorNode === y, s.focusOffset, s.toString()].join("|"));
  s.extend(x, 1);
  print([s.toString(), s.anchorOffset, s.focusOffset].join("|"));
  s.collapseToStart();
  print([s.type, s.anchorNode === x, s.anchorOffset].join("|"));
  s.empty();
  try {
    s.getRangeAt(0);
  } catch (e) {
    print(e.name);
  }
  try {
    r.setStart(x, 5);
  } catch (e) {
    print(e.name);
  }
  const box = document.createElement("div");
  box.append(r.cloneContents());
  print(box.innerHTML);
  const middle = host.children[1];
  box.replaceChildren(r.extractContents());
  print(
    [
      box.innerHTML,
      box.children[1] === middle,
      host.innerHTML,
      r.collapsed,
      r.startContainer === host,
      r.startOffset
    ].join("|")
  );
  r.selectNode(host.lastChild);
  r.surroundContents(document.createElement("span"));
  print(host.innerHTML);
  r.selectNodeContents(host);
  host.prepend("pq");
  print([r.startOffset, r.endOffset, r.toString()].join("|"));
  const t = host.firstChild;
  r.setStart(t, 1);
  r.setEnd(t, 2);
  t.insertData(0, "ab");
  print([r.startOffset, r.endOffset, r.toString()].join("|"));
  const tail = t.splitText(2);
  print([r.startContainer === tail, r.startOffset, r.endOffset].join("|"));
  host.normalize();
  print([r.startContainer === t, r.startOffset, r.endOffset].join("|"));
  s.addRange(r);
  s.deleteFromDocument();
  print([t.data, r.collapsed, s.type].join("|"));
  t.remove();
  print([r.startContainer === host, r.startOffset].join("|"));
  s.removeAllRanges();
  r.selectNodeContents(document.createElement("table"));
  print(r.createContextualFragment("<tr><td>A").firstChild.localName);
  host.textContent = "abcd";
  const text = host.firstChild;
  s.setBaseAndExtent(text, 1, text, 3);
  const snapshot = s.getComposedRanges()[0];
  const fixed = new window.StaticRange({
    startContainer: text,
    startOffset: 1,
    endContainer: text,
    endOffset: 3
  });
  text.replaceData(0, 2, "X");
  print(
    [
      snapshot instanceof window.StaticRange,
      fixed instanceof window.AbstractRange,
      fixed.collapsed,
      snapshot.startOffset,
      snapshot.endOffset,
      s.anchorOffset,
      s.focusOffset
    ].join("|")
  );
  r.setStart(text, 1);
  r.collapse(true);
  const mark = document.createElement("em");
  mark.textContent = "!";
  r.insertNode(mark);
  print([host.innerHTML, r.toString(), r.endContainer === host, r.endOffset].join("|"));
  r.setStartAfter(mark);
  r.setEndBefore(mark);
  print([r.collapsed, r.startOffset, r.endOffset].join("|"));
  r.setStartBefore(mark);
  r.setEndAfter(mark);
  print(
    [r.toString(), r.intersectsNode(mark), r.intersectsNode(mark.nextSibling)].join("|")
  );
  s.selectAllChildren(host);
  print([s.toString(), s.containsNode(mark), s.rangeCount].join("|"));
  s.collapseToEnd();
  print([s.focusOffset, s.type, s.direction].join("|"));
  s.setPosition(null);
  print([s.type, s.focusNode === null, s.getComposedRanges().length].join("|"));
  const detached = document.createElement("p");
  r.selectNodeContents(detached);
  s.addRange(r);
  print([s.rangeCount, r.isPointInRange(host, 0)].join("|"));
  try {
    r.comparePoint(host, 0);
  } catch (e) {
    print(e.name);
  }
  try {
    s.removeRange(r);
  } catch (e) {
    print(e.name);
  }
  r.selectNodeContents(host);
  s.addRange(r);
  print(
    [String(r), String(s), s.containsNode(host), s.containsNode(host, true)].join("|")
  );
  r.selectNodeContents(detached);
  print(
    [s.rangeCount, s.anchorNode === null, s.type, r.startContainer === detached].join(
      "|"
    )
  );
  s.removeAllRanges();
  r.selectNodeContents(host);
  r.detach();
  s.addRange(r);
  s.addRange(copy);
  print([s.getRangeAt(0) === r, s.rangeCount].join("|"));
  s.removeRange(r);
  print([s.rangeCount, s.isCollapsed].join("|"));
  r.setStart(host.firstChild, 0);
  r.setEnd(host.lastChild, 1);
  r.deleteContents();
  print(
    [host.innerHTML, r.startContainer === host, r.startOffset, r.collapsed].join("|")
  );
}
