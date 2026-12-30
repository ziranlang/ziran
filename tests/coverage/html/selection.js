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

  host.style.cssText =
    "position:absolute;left:30px;top:40px;width:65px;font:20px/28px Arial";
  host.textContent = "Wi  Wi Wi";
  const runText = host.firstChild;
  r.selectNodeContents(runText);
  const lines = r.getClientRects(),
    bounds = r.getBoundingClientRect();
  print(
    [
      lines instanceof window.DOMRectList,
      lines.length,
      lines.item(0) instanceof window.DOMRect,
      Math.round(bounds.left),
      Math.round(bounds.top),
      Math.round(bounds.width),
      Math.round(bounds.height)
    ].join("|")
  );
  for (let i = 0; i < lines.length; i++) {
    const line = lines[i];
    const caret = document.caretPositionFromPoint(
      line.left + 1,
      line.top + line.height / 2
    );
    print(
      [
        Math.round(line.width),
        Math.round(line.height),
        caret instanceof window.CaretPosition,
        caret.offsetNode === runText,
        caret.offset
      ].join("|")
    );
  }
  r.setStart(runText, 3);
  r.setEnd(runText, 4);
  print(
    [
      Math.round(r.getBoundingClientRect().width),
      Math.round(r.getBoundingClientRect().left)
    ].join("|")
  );
  r.setStart(runText, 1);
  r.setEnd(runText, 2);
  const narrow = r.getBoundingClientRect();
  r.setStart(runText, 0);
  r.setEnd(runText, 1);
  const wide = r.getBoundingClientRect();
  print(
    [Math.round(wide.width), Math.round(narrow.width), Math.round(narrow.left)].join(
      "|"
    )
  );
  r.collapse(false);
  const cursor = r.getBoundingClientRect();
  const hit = document.caretPositionFromPoint(cursor.left, cursor.top + 5);
  for (const value of [NaN, Infinity, -Infinity, 1e40]) {
    for (const method of [
      "caretPositionFromPoint",
      "elementFromPoint",
      "elementsFromPoint"
    ]) {
      try {
        const point = document[method](cursor.left, value);
        print(point === null ? "outside" : Array.isArray(point) ? point.length : "hit");
      } catch (error) {
        print(error.name);
      }
    }
  }
  const legacy = document.caretRangeFromPoint(cursor.left, cursor.top + 5);
  print(
    [
      legacy instanceof window.Range,
      legacy.collapsed,
      legacy.startContainer === hit.offsetNode,
      legacy.startOffset,
      document.caretRangeFromPoint(-1, 0) === null,
      document.caretRangeFromPoint(4294967295, 0) === null,
      document.caretRangeFromPoint() instanceof window.Range
    ].join("|")
  );
  runText.insertData(0, "X");
  print([legacy.startOffset, legacy.endOffset, hit.offset].join("|"));
  runText.deleteData(0, 1);
  print(
    [
      r.getClientRects().length,
      Math.round(cursor.width),
      hit.offset,
      Math.round(hit.getClientRect().left),
      document.caretPositionFromPoint(-1, 0) === null
    ].join("|")
  );
  host.innerHTML = "<span>abc</span><span>de</span>";
  r.selectNode(host.firstChild);
  print(
    [r.getClientRects().length, Math.round(r.getBoundingClientRect().width)].join("|")
  );
  r.setStart(host.firstChild.firstChild, 1);
  r.setEnd(host.lastChild.firstChild, 1);
  print(
    [r.getClientRects().length, Math.round(r.getBoundingClientRect().width)].join("|")
  );
  host.style.width = "45px";
  host.textContent = "Wi   Wi";
  r.selectNodeContents(host.firstChild);
  const wrapped = r.getClientRects()[1];
  print(
    [
      Math.round(wrapped.width),
      document.caretPositionFromPoint(wrapped.x + 1, wrapped.y + 8).offset
    ].join("|")
  );
  function fragments(object) {
    const rects = object.getClientRects(),
      parts = [];
    for (let index = 0; index < rects.length; index++) {
      const part = rects[index];
      parts.push(
        [
          Math.round(part.left),
          Math.round(part.top),
          Math.round(part.width),
          Math.round(part.height)
        ].join(",")
      );
    }
    print(parts.join("|"));
  }
  host.style.width = "65px";
  host.innerHTML = "<span>Wi Wi Wi Wi Wi</span>";
  const inline = host.firstChild;
  fragments(inline);
  r.selectNode(inline);
  fragments(r);
  r.selectNodeContents(inline);
  fragments(r);
  host.style.width = "200px";
  host.textContent = "ab אבג cd";
  for (const direction of ["ltr", "rtl"]) {
    host.dir = direction;
    r.selectNodeContents(host.firstChild);
    fragments(r);
    const visualRuns = r.getClientRects();
    for (let index = 0; index < visualRuns.length; index++) {
      const run = visualRuns[index];
      print(
        [
          document.caretPositionFromPoint(run.left + 1, run.top + 8).offset,
          document.caretPositionFromPoint(run.right - 1, run.top + 8).offset
        ].join("|")
      );
    }
    r.setStart(host.firstChild, direction === "ltr" ? 3 : 2);
    r.collapse(true);
    fragments(r);
    r.setStart(host.firstChild, 3);
    r.setEnd(host.firstChild, 5);
    fragments(r);
    const hebrew = r.getBoundingClientRect();
    print(
      [
        document.caretPositionFromPoint(hebrew.left + 1, hebrew.top + 8).offset,
        document.caretPositionFromPoint(hebrew.right - 1, hebrew.top + 8).offset
      ].join("|")
    );
    r.setStart(host.firstChild, 1);
    r.setEnd(host.firstChild, 8);
    fragments(r);
  }
  for (const dir of ["ltr", "rtl"]) {
    host.dir = dir;
    for (const markup of [
      "<span>אב</span><span>גד</span>",
      "<span>אב</span> <span>גד</span>",
      "<span>ab</span>   <span>cd</span>",
      "<span>ab  </span><span>  cd</span>",
      '<span style="white-space:pre">ab   </span><span>cd</span>',
      "<span>אב </span><span>גד</span>",
      "<span>ab</span><span> cd</span>",
      "<span>ab</span><span>אב</span><span>cd</span>",
      "<span>אב</span><span>cd</span><span>גד</span>"
    ]) {
      host.innerHTML = markup;
      r.selectNodeContents(host);
      fragments(r);
      const startSpan = host.firstChild;
      const firstText = startSpan.firstChild;
      const lastText = host.lastChild.firstChild;
      for (const backwards of [false, true]) {
        if (backwards) {
          s.setBaseAndExtent(lastText, 1, firstText, 1);
        } else {
          s.setBaseAndExtent(firstText, 1, lastText, 1);
        }
        const selected = s.getRangeAt(0);
        print(
          [
            s.direction,
            s.toString(),
            selected.toString(),
            selected.startContainer === firstText,
            selected.endContainer === lastText,
            s.containsNode(startSpan, true),
            s.containsNode(startSpan, false)
          ].join("|")
        );
        fragments(selected);
      }
      s.removeAllRanges();
      const startBox = startSpan.getBoundingClientRect();
      const position = document.caretPositionFromPoint(
        startBox.left + startBox.width / 2,
        startBox.top + 8
      );
      print([position.offsetNode === startSpan.firstChild, position.offset].join("|"));
    }
  }
  host.dir = "auto";
  host.style.fontFamily = "DejaVu Sans";
  for (const word of ["سلام", "مرحبا", "éx", "office", "AV"]) {
    host.textContent = word;
    r.selectNodeContents(host.firstChild);
    fragments(r);
    const advances = [];
    for (let index = 0; index < word.length; index++) {
      r.setStart(host.firstChild, index);
      r.setEnd(host.firstChild, index + 1);
      const glyph = r.getBoundingClientRect();
      advances.push([Math.round(glyph.left), Math.round(glyph.width)].join(","));
    }
    print(advances.join("|"));
  }
  host.remove();
  r.selectNodeContents(runText);
  print([r.getClientRects().length, r.getBoundingClientRect().height].join("|"));
}
