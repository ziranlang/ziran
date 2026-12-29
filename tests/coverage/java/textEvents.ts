import type { Case } from "./cases.ts";

export const textEvents: Case[] = [];
const hit = "java.awt.font.TextHitInfo";
const input = "java.awt.event.InputMethodEvent";
const text = "java.awt.event.TextEvent";
const declarations = `import ${hit};import ${input};import ${text};`;

function add(api: string, setup: string, expression: string) {
  textEvents.push({
    id: "text-event-" + api,
    api,
    section: "",
    declarations,
    setup,
    expression,
    batch: true
  });
}

const hits = `var l=TextHitInfo.leading(3);var t=TextHitInfo.trailing(2);`;
for (const factory of ["leading", "trailing", "beforeOffset", "afterOffset"]) {
  add(
    `${hit}.${factory}(int)`,
    `var h=TextHitInfo.${factory}(0);`,
    'h.getCharIndex()+"/"+h.isLeadingEdge()+"/"+h.getInsertionIndex()'
  );
}
for (const name of [
  "getCharIndex",
  "getInsertionIndex",
  "isLeadingEdge",
  "toString",
  "hashCode"
]) {
  add(`${hit}.${name}()`, hits, `l.${name}()+"/"+t.${name}()`);
}
add(
  `${hit}.getOtherHit()`,
  hits,
  'l.getOtherHit().equals(t)+"/"+t.getOtherHit().equals(l)+"/"+l.getOtherHit().getOtherHit().equals(l)'
);
add(
  `${hit}.getOffsetHit(int)`,
  hits,
  'l.getOffsetHit(-4).toString()+"/"+t.getOffsetHit(8).toString()+"/"+l.getCharIndex()'
);
add(
  `${hit}.equals(${hit})`,
  hits,
  'l.equals(TextHitInfo.leading(3))+"/"+l.equals(TextHitInfo.trailing(3))+"/"+l.equals(t)+"/"+l.equals(null)'
);
add(
  `${hit}.equals(java.lang.Object)`,
  hits + 'Object other=TextHitInfo.trailing(2);Object word="2T";',
  't.equals(other)+"/"+t.equals(word)+"/"+l.equals(other)'
);
const head = "var p=new java.awt.Panel();" + hits;
const rich = head + 'var it=new java.text.AttributedString("aBcde").getIterator();';
const sample = rich + "var e=new InputMethodEvent(p,1100,987654321L,it,2,l,t);";
const caret = head + "var e=new InputMethodEvent(p,1101,l,null);";
const prefix = `${input}.InputMethodEvent(java.awt.Component,int,`;
const tail = `${hit},${hit})`;
const iterator = "java.text.AttributedCharacterIterator,int,";
add(
  prefix + tail,
  caret +
    "boolean invalid=false;try{new InputMethodEvent(p,1099,null,null);}catch(IllegalArgumentException bad){invalid=true;}",
  'invalid+"/"+(e.getSource()==p)+"/"+(e.getText()==null)+"/"+e.getCommittedCharacterCount()+"/"+(e.getCaret()==l)+"/"+(e.getVisiblePosition()==null)'
);
add(
  prefix + iterator + tail,
  rich +
    "var e=new InputMethodEvent(p,1100,it,5,null,t);int rejected=0;try{new InputMethodEvent(p,1101,it,0,l,t);}catch(IllegalArgumentException bad){rejected++;}try{new InputMethodEvent(p,1100,it,6,l,t);}catch(IllegalArgumentException bad){rejected++;}",
  'rejected+"/"+(e.getText()==it)+"/"+e.getCommittedCharacterCount()+"/"+(e.getVisiblePosition()==t)+"/"+(e.getWhen()>0)'
);
add(
  prefix + "long," + iterator + tail,
  sample,
  'e.getID()+"/"+e.getWhen()+"/"+(e.getText()==it)+"/"+e.getCommittedCharacterCount()'
);
add(
  input + ".getText()",
  sample + "it.setIndex(3);",
  '(e.getText()==it)+"/"+e.getText().getIndex()'
);
add(input + ".getCommittedCharacterCount()", sample, "e.getCommittedCharacterCount()");
add(input + ".getWhen()", sample, "e.getWhen()");
add(input + ".getCaret()", sample, '(e.getCaret()==l)+"/"+e.getCaret().getCharIndex()');
add(
  input + ".getVisiblePosition()",
  sample,
  '(e.getVisiblePosition()==t)+"/"+e.getVisiblePosition().isLeadingEdge()'
);
add(
  input + ".isConsumed()",
  caret + "boolean before=e.isConsumed();e.consume();",
  'before+"/"+e.isConsumed()'
);
add(
  input + ".consume()",
  sample + "e.consume();e.consume();",
  'e.isConsumed()+"/"+(e.getText()==it)'
);
add(
  input + ".paramString()",
  sample + "it.setIndex(4);",
  'e.paramString()+"/"+it.getIndex()+"/"+new InputMethodEvent(p,1101,null,t).paramString()'
);
add(
  text + ".TextEvent(java.lang.Object,int)",
  'Object source="field";var e=new TextEvent(source,900);',
  '(e.getSource()==source)+"/"+e.getID()'
);
add(
  text + ".paramString()",
  'var e=new TextEvent("field",900);',
  'e.paramString()+"/"+new TextEvent("field",99).paramString()'
);
