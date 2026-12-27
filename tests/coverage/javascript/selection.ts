import type { Probes } from "../typescript/probes.ts";

export function selections(p: Probes) {
  function run(name: string, body: string) {
    p.run(name, body);
    p.programs[p.programs.length - 1].browser = true;
  }
  const setup = 'const el=document.createElement("div");document.body.appendChild(el);';
  for (const name of ["DOMRect", "DOMRectReadOnly"]) {
    const rect = `const rect=new ${name}(3,7,-9,-11);`;
    run(name, rect + "print(rect.left,rect.right,rect.top,rect.bottom);");
    run(
      name + ".prototype",
      rect + `print(Object.getPrototypeOf(rect)===${name}.prototype);`
    );
    run(
      name + ".fromRect",
      `const r=${name}.fromRect({x:9,height:-4});print(r.x,r.y,r.width,r.height,r.top);`
    );
    for (const key of ["x", "y", "width", "height"]) {
      const mutate =
        name === "DOMRect"
          ? `rect.${key}=41;print(rect.${key},rect.left,rect.top,rect.right,rect.bottom);`
          : "";
      run(name + "." + key, rect + `print(rect.${key});${mutate}`);
    }
  }
  for (const key of ["x", "y", "width", "height"]) {
    run(
      "DOMRectInit." + key,
      `const r=DOMRect.fromRect({${key}:-3.25});print(r.x,r.y,r.width,r.height);`
    );
  }
  for (const key of ["left", "right", "top", "bottom"]) {
    run(
      "DOMRectReadOnly." + key,
      `print(new DOMRectReadOnly(8,10,-7,-9).${key},new DOMRectReadOnly(8,10,7,9).${key});`
    );
  }
  run(
    "DOMRectReadOnly.toJSON",
    "const r=new DOMRectReadOnly(5,6,7,8).toJSON();print(r.x,r.y,r.width,r.height,r.right,r.bottom);"
  );
  const box =
    setup +
    'el.style.cssText="position:fixed;left:7px;top:9px;width:30px;height:40px";';
  run(
    "Element.getBoundingClientRect",
    box + "const r=el.getBoundingClientRect();print(r.x,r.y,r.width,r.height);"
  );
  run(
    "Element.getClientRects",
    box +
      "print(el.getClientRects().length);el.remove();print(el.getClientRects().length);"
  );
  const list = box + "const list=el.getClientRects();";
  run("DOMRectList", list + "print(list instanceof DOMRectList,list[0].width);");
  run(
    "DOMRectList.prototype",
    list + "print(Object.getPrototypeOf(list)===DOMRectList.prototype);"
  );
  run("DOMRectList.item", list + "print(list.item(0)===list[0],list.item(1));");
  run(
    "DOMRectList.length",
    list + "el.remove();print(list.length,el.getClientRects().length);"
  );
  run(
    "DOMRectList.[Symbol.iterator]",
    list +
      "const it=list[Symbol.iterator]();print(it.next().value!.width,it.next().done);"
  );
  const range = box + "const r=document.createRange();r.selectNode(el);";
  run(
    "Range.getBoundingClientRect",
    range + "const b=r.getBoundingClientRect();print(b.x,b.y,b.width,b.height);"
  );
  run(
    "Range.getClientRects",
    range + "const rects=r.getClientRects();print(rects.length,rects[0].width);"
  );
  const text =
    setup +
    `const t=document.createTextNode("example");el.appendChild(t);
    const r=document.createRange();r.setStart(t,1);r.setEnd(t,4);`;
  const selection =
    text + "const s=document.getSelection()!;s.removeAllRanges();s.addRange(r);";
  run(
    "Document.getSelection",
    selection + "print(document.getSelection()===s,s.toString());"
  );
  run(
    "Window.getSelection",
    selection + "print(window.getSelection()===s,s.toString());"
  );
  run("Selection", selection + "print(s instanceof Selection,s.toString());");
  const cases: Record<string, string> = {
    prototype: "print(Object.getPrototypeOf(s)===Selection.prototype);",
    addRange: "print(s.rangeCount,s.toString());",
    anchorNode: "print(s.anchorNode===t);",
    anchorOffset: "print(s.anchorOffset);",
    focusNode: "print(s.focusNode===t);",
    focusOffset: "print(s.focusOffset);",
    collapse: "s.collapse(t,2);print(s.anchorOffset,s.isCollapsed);",
    collapseToEnd: "s.collapseToEnd();print(s.anchorOffset,s.focusOffset);",
    collapseToStart: "s.collapseToStart();print(s.anchorOffset,s.focusOffset);",
    containsNode: "print(s.containsNode(el,true),s.containsNode(el,false));",
    deleteFromDocument: "s.deleteFromDocument();print(t.data,s.isCollapsed);",
    direction: "print(s.direction);s.setBaseAndExtent(t,4,t,1);print(s.direction);",
    empty: "s.empty();print(s.rangeCount,s.anchorNode);",
    extend: "s.extend(t,6);print(s.toString(),s.focusOffset);",
    getComposedRanges:
      "const ranges=s.getComposedRanges();print(ranges.length,ranges[0].startOffset,ranges[0].endOffset);",
    getRangeAt: "print(s.getRangeAt(0)===r);",
    isCollapsed: "print(s.isCollapsed);s.collapseToStart();print(s.isCollapsed);",
    modify: 's.modify("extend","forward","character");print(s.toString());',
    rangeCount: "print(s.rangeCount);s.removeAllRanges();print(s.rangeCount);",
    removeAllRanges: "s.removeAllRanges();print(s.rangeCount,s.focusNode);",
    removeRange: "s.removeRange(r);print(s.rangeCount,s.anchorNode);",
    selectAllChildren: "s.selectAllChildren(el);print(s.toString());",
    setBaseAndExtent:
      "s.setBaseAndExtent(t,5,t,1);print(s.anchorOffset,s.focusOffset,s.toString());",
    setPosition: "s.setPosition(t,6);print(s.anchorOffset,s.focusOffset);",
    toString: "print(s.toString());",
    type: "print(s.type);s.collapseToStart();print(s.type);"
  };
  for (const [member, body] of Object.entries(cases)) {
    run("Selection." + member, selection + body);
  }
}
