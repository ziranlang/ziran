import fs from "node:fs";
import type { Case } from "./cases.ts";

export const synthPainters: Case[] = [];
const pkg = "javax.swing.plaf.synth.";
const painter = pkg + "SynthPainter.";
const context = pkg + "SynthContext";
const region = pkg + "Region";
const style = pkg + "SynthStyle";
const color = pkg + "ColorType";
const signatures: string[] = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
).features.map((f: { name: string }) => f.name);
const paints = signatures.filter((api) => api.startsWith(painter + "paint"));
const hooks = new Map<string, number>();
for (const api of paints) {
  const method = api.slice(painter.length, api.indexOf("("));
  const count = api.split(",").length;
  hooks.set(method, Math.min(count, hooks.get(method) ?? count));
}
// Only override the short forms. JDK 21 forwards the orientation overloads
// to them, preserving the tab index for tab painters. Each callback leaves
// a distinct mark in the image, using both the context and the Graphics.
const overrides = Array.from(
  hooks,
  (
    [name, n],
    i
  ) => `public void ${name}(SynthContext c,Graphics g,int x,int y,int w,int h${n === 7 ? ",int extra" : ""}){
 stamp(c,g,x,y,w,h,${i + 1},${n === 7 ? "extra" : "0"});
}`
).join("\n");
const declarations = `import javax.swing.plaf.synth.SynthPainter;
import javax.swing.plaf.synth.SynthContext;
import javax.swing.plaf.synth.SynthStyle;
import javax.swing.plaf.synth.SynthStyleFactory;
import javax.swing.plaf.synth.ColorType;
import javax.swing.plaf.synth.Region;
import javax.swing.JComponent;
import java.awt.Color;
import java.awt.Font;
import java.awt.Graphics;
import java.awt.image.BufferedImage;
class Ink extends ColorType {Ink(String name){super(name);}}
class Theme extends SynthStyle {
 Theme(){super();}
 public Color getColorForState(SynthContext c,ColorType t){return new java.awt.Color(c.getComponentState(),t.getID(),19);}
 public Font getFontForState(SynthContext c){return new java.awt.Font("Dialog",1,c.getComponentState()+7);}
}
class Factory extends SynthStyleFactory {
 Theme panel=new Theme();Theme thumb=new Theme();
 Factory(){super();}
 public SynthStyle getStyle(JComponent c,Region r){return r.isSubregion()?thumb:panel;}
}
class Plain extends SynthPainter {Plain(){super();}}
class Mark extends SynthPainter {
 BufferedImage image=new java.awt.image.BufferedImage(9,8,2);int calls=0;
 void stamp(SynthContext c,Graphics g,int x,int y,int w,int h,int hook,int extra){
  calls++;image.setRGB(x+w-1,y+h-1,new java.awt.Color(hook,g.getColor().getGreen(),c.getComponentState()+extra).getRGB());
 }
 ${overrides}
}
class Oriented extends Mark {
 int direction=-1;
 public void paintSliderBorder(SynthContext c,Graphics g,int x,int y,int w,int h,int dir){
  direction=dir;super.paintSliderBorder(c,g,x,y,w,h,dir);
 }
}
class Painted extends Theme {
 SynthPainter painter=new Plain();
 public SynthPainter getPainter(SynthContext c){return painter;}
 public boolean isOpaque(SynthContext c){return !c.getRegion().isSubregion();}
}`;

function check(api: string, setup: string, expression: string) {
  if (!signatures.includes(api)) {
    throw Error(api);
  }
  synthPainters.push({
    id: "synth-" + api,
    api,
    section: "",
    declarations,
    setup,
    expression,
    batch: true
  });
}

const base = `var component=new javax.swing.JPanel();var theme=new Theme();var r=${region}.SCROLL_BAR_THUMB;var c=new ${context}(component,r,theme,5);`;
const canvas =
  base +
  `var ink=new Mark();var g=ink.image.getGraphics();g.setColor(new java.awt.Color(27,42,55));SynthPainter empty=new Plain();SynthPainter p=ink;`;
check(
  painter + "SynthPainter()",
  canvas + `empty.paintPanelBorder(c,g,2,1,4,3);p.paintPanelBorder(c,g,2,1,4,3);`,
  '(empty!=p)+"/"+ink.calls+"/"+ink.image.getRGB(5,3)'
);
for (const api of paints) {
  const method = api.slice(painter.length, api.indexOf("("));
  const count = api.split(",").length;
  const call = `.${method}(c,g,2,1,4,3${count >= 7 ? ",3" : ""}${count === 8 ? ",1" : ""});`;
  const oriented = method === "paintSliderBorder" && count === 7;
  const extra = oriented
    ? `var second=new Oriented();SynthPainter another=second;another${call}`
    : "";
  const observed =
    'before+"/"+ink.calls+"/"+ink.image.getRGB(5,3)+"/"+ink.image.getRGB(6,3)+"/"+g.getColor().getGreen()';
  check(
    api,
    canvas + `empty${call}int before=ink.image.getRGB(5,3);p${call}` + extra,
    observed +
      (oriented
        ? '+"/"+second.direction+"/"+second.calls+"/"+second.image.getRGB(5,3)'
        : "")
  );
}
check(
  `${context}.SynthContext(javax.swing.JComponent,${region},${style},int)`,
  base,
  '(c.getComponent()==component)+"/"+(c.getRegion()==r)+"/"+(c.getStyle()==theme)+"/"+c.getComponentState()'
);
check(
  `${context}.getComponent()`,
  base + "component.setSize(19,12);",
  "c.getComponent().getWidth()"
);
check(
  `${context}.getRegion()`,
  base,
  'c.getRegion().getName()+"/"+c.getRegion().isSubregion()'
);
check(
  `${context}.getStyle()`,
  base,
  '(c.getStyle()==theme)+"/"+c.getStyle().isOpaque(c)'
);
check(
  `${context}.getComponentState()`,
  base + `var b=new ${context}(component,r,theme,513);`,
  'c.getComponentState()+"/"+b.getComponentState()'
);
check(`${style}.SynthStyle()`, base, '(theme!=new Theme())+"/"+theme.isOpaque(c)');
check(
  `${style}.getColorForState(${context},${color})`,
  base + "var v=theme.getColorForState(c,ColorType.FOCUS);",
  'v.getRed()+"/"+v.getGreen()'
);
check(
  `${style}.getFontForState(${context})`,
  base,
  "theme.getFontForState(c).getSize()"
);
check(
  `${style}.getInsets(${context},java.awt.Insets)`,
  base + "var i=new java.awt.Insets(3,4,5,6);var v=theme.getInsets(c,i);",
  '(v==i)+"/"+v.top+"/"+v.left+"/"+v.bottom+"/"+v.right+"/"+theme.getInsets(c,null).top'
);
check(
  `${style}.getPainter(${context})`,
  base + "var other=new Painted();SynthStyle custom=other;",
  '(theme.getPainter(c)==null)+"/"+(custom.getPainter(c)==other.painter)'
);
check(
  `${style}.isOpaque(${context})`,
  base + "SynthStyle custom=new Painted();",
  'theme.isOpaque(c)+"/"+custom.isOpaque(c)'
);
check(
  `${style}Factory.SynthStyleFactory()`,
  base + "var f=new Factory();",
  "f.getStyle(component,r)==f.thumb"
);
check(
  `${style}Factory.getStyle(javax.swing.JComponent,${region})`,
  base + "var f=new Factory();SynthStyleFactory factory=f;",
  `(factory.getStyle(component,r)==f.thumb)+"/"+(factory.getStyle(component,${region}.PANEL)==f.panel)`
);
for (const key of [
  "FOREGROUND",
  "BACKGROUND",
  "TEXT_FOREGROUND",
  "TEXT_BACKGROUND",
  "FOCUS"
]) {
  check(
    `${color}.${key}`,
    `var value=ColorType.${key};`,
    `value.getID()+"/"+value.toString()+"/"+(value==ColorType.${key})`
  );
}
check(
  color + ".MAX_COUNT",
  "",
  'ColorType.MAX_COUNT+"/"+(ColorType.FOCUS.getID()<ColorType.MAX_COUNT)'
);
const inks = 'var a=new Ink("shadow");var b=new Ink("shadow");';
check(
  color + ".ColorType(java.lang.String)",
  inks,
  'a.toString()+"/"+(b.getID()-a.getID())+"/"+(a!=b)'
);
check(
  color + ".getID()",
  inks,
  '(a.getID()>=ColorType.MAX_COUNT)+"/"+(a.getID()+1==b.getID())'
);
check(
  color + ".toString()",
  inks,
  'b.toString()+"/"+ColorType.TEXT_BACKGROUND.toString()'
);
