import fs from "node:fs";
import type { Case } from "./cases.ts";

export const events: Case[] = [];
const inventory = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
).features.map((f: { name: string }) => f.name) as string[];
const awt = "java.awt.event.",
  swing = "javax.swing.event.";
const fixtures: Record<string, [string[], string, string[]]> = {
  "java.util.EventObject": [['"editor"'], "a.getSource()", ["getSource", "toString"]],
  "java.beans.PropertyChangeEvent": [
    ['"editor","color","green","gold"'],
    'a.getPropertyName()+"/"+a.getNewValue()',
    ["getPropertyName", "getOldValue", "getNewValue", "toString"]
  ],
  "java.beans.IndexedPropertyChangeEvent": [
    ['"editor","color","green","gold",8'],
    "a.getIndex()",
    ["getIndex"]
  ],
  [swing + "ChangeEvent"]: [["p"], "a.getSource()==p", []],
  [swing + "MenuEvent"]: [["p"], "a.getSource()==p", []],
  [swing + "PopupMenuEvent"]: [["p"], "a.getSource()==p", []],
  [swing + "ListDataEvent"]: [
    ["p,1,17,3"],
    'a.getIndex0()+"/"+a.getIndex1()',
    ["getType", "getIndex0", "getIndex1", "toString"]
  ],
  [swing + "ListSelectionEvent"]: [
    ['"list",3,17,true'],
    'a.getLastIndex()+"/"+a.getValueIsAdjusting()',
    ["getFirstIndex", "getLastIndex", "getValueIsAdjusting", "toString"]
  ],
  [swing + "AncestorEvent"]: [
    ["p,1,q,r"],
    "a.getAncestor()==q",
    ["getAncestor==q", "getAncestorParent==r", "getComponent==p"]
  ],
  [awt + "ActionEvent"]: [
    ['p,1001,"save"', 'p,1001,"save",3', 'p,1001,"save",789,3'],
    'a.getActionCommand()+"/"+a.getWhen()+"/"+a.getModifiers()',
    ["getActionCommand", "getWhen", "getModifiers"]
  ],
  [awt + "AdjustmentEvent"]: [
    ["bar,601,5,38", "bar,601,5,38,true"],
    'a.getValue()+"/"+a.getValueIsAdjusting()',
    ["getAdjustmentType", "getValue", "getValueIsAdjusting", "getAdjustable==bar"]
  ],
  [awt + "ComponentEvent"]: [["p,102"], "a.getComponent()==p", ["getComponent==p"]],
  [awt + "ContainerEvent"]: [
    ["p,300,q"],
    "a.getChild()==q",
    ["getContainer==p", "getChild==q"]
  ],
  [awt + "ItemEvent"]: [
    ['button,701,"red",2'],
    'a.getItem()+"/"+a.getStateChange()',
    ["getItem", "getStateChange", "getItemSelectable==button"]
  ],
  [awt + "FocusEvent"]: [
    [
      "p,1004",
      "p,1004,true",
      "p,1004,false,q",
      "p,1004,true,q,java.awt.event.FocusEvent.Cause.TRAVERSAL_FORWARD"
    ],
    'a.isTemporary()+"/"+(a.getOppositeComponent()==q)',
    ["isTemporary", "getOppositeComponent==q", "getCause.name()"]
  ],
  [awt + "HierarchyEvent"]: [
    ["p,1400,q,r", "p,1400,q,r,5"],
    'a.getChangeFlags()+"/"+(a.getChanged()==q)',
    ["getChanged==q", "getChangedParent==r", "getComponent==p", "getChangeFlags"]
  ],
  [awt + "KeyEvent"]: [
    ["p,401,789,192,65", "p,401,789,192,65,'a'", "p,401,789,192,65,'a',1"],
    'a.getKeyCode()+"/"+(int)a.getKeyChar()+"/"+a.getKeyLocation()',
    ["getKeyCode", "getKeyChar", "getKeyLocation", "isActionKey", "getExtendedKeyCode"]
  ],
  [awt + "MouseEvent"]: [
    [
      "p,501,789,64,12,17,2,true",
      "p,501,789,64,12,17,2,true,1",
      "p,501,789,64,12,17,102,107,2,true,1"
    ],
    'a.getX()+"/"+a.getYOnScreen()+"/"+a.getButton()',
    [
      "getX",
      "getY",
      "getXOnScreen",
      "getYOnScreen",
      "getButton",
      "getClickCount",
      "isPopupTrigger",
      "getModifiersEx",
      "getPoint.x",
      "getLocationOnScreen.y"
    ]
  ],
  [awt + "MouseWheelEvent"]: [
    [
      "p,507,789,64,12,17,2,false,0,3,-2",
      "p,507,789,64,12,17,102,107,2,false,0,3,-2",
      "p,507,789,64,12,17,102,107,2,false,0,3,-2,-2.75"
    ],
    'a.getXOnScreen()+"/"+a.getUnitsToScroll()+"/"+(int)(100*a.getPreciseWheelRotation())',
    [
      "getScrollType",
      "getScrollAmount",
      "getWheelRotation",
      "getUnitsToScroll",
      "getPreciseWheelRotation"
    ]
  ]
};
const panel =
  "var p=new javax.swing.JPanel();var q=new javax.swing.JPanel();var r=new javax.swing.JPanel();";
const setup = (owner: string, args: string) =>
  (args.startsWith("p,") || args === "p"
    ? panel
    : args.startsWith("bar,")
      ? "var bar=new javax.swing.JScrollBar();"
      : args.startsWith("button,")
        ? "var button=new javax.swing.JButton();"
        : "") + `var a=new ${owner}(${args});`;

function add(api: string, before: string, expression: string) {
  if (!inventory.includes(api)) {
    throw Error(api);
  }
  events.push({
    id: "event-" + api,
    api,
    section: "",
    batch: true,
    setup: before,
    expression
  });
}

for (const [owner, [all, obs, methods]] of Object.entries(fixtures)) {
  const prefix = owner + "." + owner.split(".").at(-1) + "(";
  for (const args of all) {
    const sig = inventory.filter(
      (x) => x.startsWith(prefix) && x.split(",").length === args.split(",").length
    );
    if (sig.length !== 1) {
      throw Error(owner);
    }
    add(sig[0], setup(owner, args), obs);
  }
  const init = setup(owner, all.at(-1)!);
  for (const m of methods) {
    const f = m.split(/[.=]/)[0];
    const expr = "a." + f + "()" + m.slice(f.length);
    add(
      owner + "." + f + "()",
      init,
      f === "getKeyChar"
        ? "(int)" + expr
        : f === "getPreciseWheelRotation"
          ? `(int)(100*${expr})`
          : expr
    );
  }
  if (owner === "java.beans.PropertyChangeEvent") {
    for (const f of ["setPropagationId(java.lang.Object)", "getPropagationId()"]) {
      add(
        owner + "." + f,
        init + 'a.setPropagationId("transaction");',
        "a.getPropagationId()"
      );
    }
  }
  if (owner === awt + "MouseEvent") {
    add(
      owner + ".translatePoint(int,int)",
      init + "a.translatePoint(-4,9);",
      'a.getX()+"/"+a.getY()+"/"+a.getXOnScreen()'
    );
  }
  if (owner === awt + "KeyEvent") {
    for (const [sig, action, expr] of [
      ["setKeyCode(int)", "a.setKeyCode(112);", "a.isActionKey()"],
      ["setKeyChar(char)", "a.setKeyChar('Z');", "(int)a.getKeyChar()"],
      ["setModifiers(int)", "a.setModifiers(8);", "a.isAltDown()"]
    ]) {
      add(owner + "." + sig, init + action, expr);
    }
    for (const f of [
      "getWhen",
      "getModifiers",
      "getModifiersEx",
      "isControlDown",
      "isShiftDown",
      "isAltDown",
      "isMetaDown",
      "isAltGraphDown",
      "isConsumed"
    ]) {
      add(awt + "InputEvent." + f + "()", init, `a.${f}()`);
    }
    add(awt + "InputEvent.consume()", init + "a.consume();", "a.isConsumed()");
    add("java.awt.AWTEvent.getID()", init, "a.getID()");
    add(
      "java.awt.AWTEvent.setSource(java.lang.Object)",
      init + "a.setSource(q);",
      "a.getSource()==q"
    );
  }
}
