import type { Case } from "./cases.ts";

export const multiDelegates: Case[] = [];
const roles =
  "Button ColorChooser ComboBox DesktopIcon DesktopPane FileChooser InternalFrame Label List MenuBar MenuItem OptionPane Panel PopupMenu ProgressBar RootPane ScrollBar ScrollPane Separator Slider Spinner SplitPane TabbedPane TableHeader Table Text ToolBar ToolTip Tree Viewport".split(
    " "
  );
const pkg = "javax.swing.plaf.multi.Multi";
const component = "javax.swing.JComponent";
// A shared log distinguishes primary-first traversal from independent counters.
// The two delegates disagree so each query also identifies whose result won.
const recorder = `
class Log { String calls=""; }
class Probe extends ComponentUI {
  Log log; int id; JPanel child=new javax.swing.JPanel();
  Probe(Log l,int i){super();log=l;id=i;}
  void record(String method,JComponent c){ log.calls+=method+id+"/"+c.getWidth()+";"; }
  public void installUI(JComponent c){record("install",c);}
  public void uninstallUI(JComponent c){record("uninstall",c);}
  public void paint(Graphics g,JComponent c){record("paint"+g.getColor().getRed(),c);}
  public void update(Graphics g,JComponent c){record("update"+g.getColor().getBlue(),c);}
  public boolean contains(JComponent c,int x,int y){record("hit"+x+"/"+y,c);return id==x;}
  public int getAccessibleChildrenCount(JComponent c){record("count",c);return id+3;}
  public Accessible getAccessibleChild(JComponent c,int i){record("child"+i,c);return child;}
  public Dimension getMinimumSize(JComponent c){record("min",c);return new java.awt.Dimension(id,5);}
  public Dimension getMaximumSize(JComponent c){record("max",c);return new java.awt.Dimension(id+40,35);}
  public Dimension getPreferredSize(JComponent c){record("pref",c);return new java.awt.Dimension(id+10,15);}
}
`;
const declarations = `import javax.swing.plaf.ComponentUI;
import javax.accessibility.Accessible;
import javax.swing.JPanel;
import javax.swing.JComponent;
import java.awt.Dimension;
import java.awt.Graphics;
${roles.map((r) => `import ${pkg}${r}UI;`).join("\n")}
${recorder}
${roles
  .map(
    (r) => `class ${r}Group extends Multi${r}UI {
  void attach(ComponentUI d){this.uis.addElement(d);}
  void removeFirst(){this.uis.removeElementAt(0);}
}`
  )
  .join("\n")}`;
for (const role of roles) {
  const owner = pkg + role + "UI";
  const init = `var u=new ${role}Group();var log=new Log();var a=new Probe(log,1);var b=new Probe(log,2);u.attach(a);u.attach(b);`;
  const target = `var c=new javax.swing.JPanel();c.setSize(17,11);`;
  function check(signature: string, setup: string, expression: string) {
    const api = owner + "." + signature;
    multiDelegates.push({
      api,
      id: "multi-delegate-" + api,
      batch: true,
      section: "",
      declarations,
      setup: init + setup,
      expression
    });
  }
  check(
    "uis",
    "var saved=u.getUIs();u.removeFirst();",
    '(saved[0]==a)+"/"+(saved[1]==b)+"/"+u.getUIs().length+"/"+(u.getUIs()[0]==b)'
  );
  for (const method of ["installUI", "uninstallUI"]) {
    check(`${method}(${component})`, target + `u.${method}(c);`, "log.calls");
  }
  for (const method of ["paint", "update"]) {
    check(
      `${method}(java.awt.Graphics,${component})`,
      target +
        `var image=new java.awt.image.BufferedImage(3,2,2);var g=image.getGraphics();g.setColor(new java.awt.Color(15,27,63));u.${method}(g,c);`,
      "log.calls"
    );
  }
  check(
    `contains(${component},int,int)`,
    target,
    'u.contains(c,2,9)+"/"+u.contains(c,1,3)+"/"+log.calls'
  );
  check(
    `getAccessibleChild(${component},int)`,
    target,
    '(u.getAccessibleChild(c,3)==a.child)+"/"+log.calls'
  );
  check(
    `getAccessibleChildrenCount(${component})`,
    target,
    'u.getAccessibleChildrenCount(c)+"/"+log.calls'
  );
  for (const method of ["getMinimumSize", "getMaximumSize", "getPreferredSize"]) {
    check(
      `${method}(${component})`,
      target + `var size=u.${method}(c);`,
      'size.width+"x"+size.height+"/"+log.calls'
    );
  }
}
