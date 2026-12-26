import type { Case } from "./cases.ts";
export const undo: Case[] = [];
const pkg = "javax.swing.undo.";
const event = "javax.swing.event.UndoableEditEvent";
const listener = "javax.swing.event.UndoableEditListener";
const edit = pkg + "UndoableEdit";
const simple = pkg + "AbstractUndoableEdit";
const base = `var x=new ${simple}();var y=new ${simple}();`;
function group(name: string, init: string) {
  return (sig: string, steps: string, expression: string) => {
    const api = (name.includes(".") ? name : pkg + name) + "." + sig;
    undo.push({
      api,
      id: "undo-" + api,
      batch: true,
      section: "",
      setup: base + init + steps,
      expression
    });
  };
}
for (const name of [
  "AbstractUndoableEdit",
  "UndoableEdit",
  "CompoundEdit",
  "UndoManager"
]) {
  const manager = name === "UndoManager";
  const compound = name === "CompoundEdit";
  const abstract = name === "AbstractUndoableEdit";
  const prep =
    manager || compound
      ? "a.addEdit(x);a.addEdit(y);" + (compound ? "a.end();" : "")
      : "";
  const b = group(
    name,
    abstract
      ? "var a=x;"
      : name === "UndoableEdit"
        ? `${edit} a=x;`
        : `var a=new ${pkg + name}();`
  );
  if (name !== "UndoableEdit") b(name + "()", "", 'a.canUndo()+"/"+a.canRedo()');
  b(`addEdit(${edit})`, "", "a.addEdit(y)");
  b("canUndo()", prep + "a.undo();", "a.canUndo()");
  b("canRedo()", prep + "a.undo();", "a.canRedo()");
  b("undo()", prep + "a.undo();", 'x.canRedo()+"/"+y.canRedo()');
  b("redo()", prep + "a.undo();a.redo();", 'x.canUndo()+"/"+y.canUndo()');
  for (const dir of ["Undo", "Redo"])
    b(
      `get${dir}PresentationName()`,
      prep + (dir === "Redo" ? "a.undo();" : ""),
      `a.get${dir}PresentationName()`
    );
  if (!manager) {
    b("die()", prep + "a.die();", "!x.canUndo()&&!a.canUndo()");
    b("isSignificant()", prep, "a.isSignificant()");
    b("getPresentationName()", prep, "a.getPresentationName()");
  }
  if (!compound && !manager) b(`replaceEdit(${edit})`, "", "a.replaceEdit(y)");
  if (manager || compound)
    b("end()", "a.addEdit(x);a.end();", 'a.canUndo()+"/"+a.addEdit(y)');
  if (compound)
    b(
      "isInProgress()",
      "boolean open=a.isInProgress();a.end();",
      "open&&!a.isInProgress()"
    );
  if (manager) {
    b("getLimit()", "", "a.getLimit()");
    b(
      "setLimit(int)",
      prep + "a.setLimit(1);",
      'a.getLimit()+"/"+x.canUndo()+"/"+y.canUndo()'
    );
    b(
      "discardAllEdits()",
      prep + "a.undo();a.discardAllEdits();",
      'a.canUndo()+"/"+y.canRedo()'
    );
    b("canUndoOrRedo()", prep + "a.undo();", "a.canUndoOrRedo()");
    b(
      "undoOrRedo()",
      prep + "a.undoOrRedo();boolean undone=y.canRedo();a.undoOrRedo();",
      "undone&&y.canUndo()"
    );
    b(
      "getUndoOrRedoPresentationName()",
      prep + "a.undo();",
      "a.getUndoOrRedoPresentationName()"
    );
    b(
      `undoableEditHappened(${event})`,
      `a.undoableEditHappened(new ${event}(a,x));a.undo();`,
      "x.canRedo()"
    );
  }
}
const evt = group(event, `var e=new ${event}(x,y);`);
evt(`UndoableEditEvent(java.lang.Object,${edit})`, "", "e.getSource()==x");
evt("getEdit()", "", "e.getEdit()==y");
const support = "UndoableEditSupport";
const init = `var a=new ${pkg + support}(x);int[] hits={0};${listener} f=e->{if(e.getSource()==x)hits[0]+=1;};a.addUndoableEditListener(f);`;
const b = group(support, init);
group(support, `var a=new ${pkg + support}();`)(
  support + "()",
  "",
  "a.getUpdateLevel()"
);
b(support + "(java.lang.Object)", "a.postEdit(y);", "hits[0]");
b(`addUndoableEditListener(${listener})`, "a.postEdit(x);a.postEdit(y);", "hits[0]");
b(
  `removeUndoableEditListener(${listener})`,
  "a.removeUndoableEditListener(f);a.postEdit(y);",
  "hits[0]"
);
b("getUndoableEditListeners()", "", "a.getUndoableEditListeners()[0]==f");
b("getUpdateLevel()", "a.beginUpdate();a.beginUpdate();", "a.getUpdateLevel()");
b("beginUpdate()", "a.beginUpdate();a.postEdit(x);", "hits[0]");
b(
  "endUpdate()",
  "a.beginUpdate();a.postEdit(x);a.beginUpdate();a.postEdit(y);a.endUpdate();a.endUpdate();",
  "hits[0]"
);
b(
  `postEdit(${edit})`,
  `var m=new ${pkg}UndoManager();a.addUndoableEditListener(m);a.beginUpdate();a.postEdit(x);a.postEdit(y);a.endUpdate();m.undo();`,
  "x.canRedo()&&y.canRedo()"
);
group(listener, init)(
  `undoableEditHappened(${event})`,
  `f.undoableEditHappened(new ${event}(x,y));`,
  "hits[0]"
);
