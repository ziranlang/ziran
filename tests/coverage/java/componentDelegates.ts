import type { Case } from "./cases.ts";

export const componentDelegates: Case[] = [];
const plaf = "javax.swing.plaf.";
const simple =
  "Button ColorChooser Component DesktopIcon DesktopPane InternalFrame Label MenuBar MenuItem Panel ProgressBar RootPane ScrollBar ScrollPane Separator Slider Spinner TableHeader Table ToolBar ToolTip Viewport".split(
    " "
  );
const groups = [
  "ComboBox",
  "FileChooser",
  "List",
  "OptionPane",
  "PopupMenu",
  "SplitPane",
  "TabbedPane",
  "Tree"
];
const roles = [...simple, ...groups];
const imports = [
  ...roles.map((r) => plaf + r + "UI"),
  ...groups.map((r) => plaf + "multi.Multi" + r + "UI"),
  ...groups.map((r) => "javax.swing.J" + r),
  "javax.swing.JComponent",
  "javax.swing.Icon",
  "javax.swing.JButton",
  "javax.swing.filechooser.FileFilter",
  "javax.swing.filechooser.FileView",
  "javax.swing.tree.TreePath",
  "java.io.File",
  "java.awt.Dimension",
  "java.awt.Graphics",
  "java.awt.Point",
  "java.awt.Rectangle",
  "java.awt.event.MouseEvent"
];
// Each recording UI implements the specialized contract. Primary and auxiliary
// delegates share a log but keep separate state, including the active tree path.
const callbacks: Record<string, string> = {
  ComboBox: `boolean shown=false;
 public void setPopupVisible(JComboBox c,boolean v){mark(c,"show"+v);shown=v;}
 public boolean isPopupVisible(JComboBox c){mark(c,"visible");return shown&&id==1;}
 public boolean isFocusTraversable(JComboBox c){mark(c,"focus");return id==2;}`,
  FileChooser: `FileView view=new LocalView();
 public FileFilter getAcceptAllFileFilter(JFileChooser c){mark(c,"accept");return new javax.swing.filechooser.FileNameExtensionFilter("Match"+id,"txt");}
 public FileView getFileView(JFileChooser c){mark(c,"view");return view;}
 public String getApproveButtonText(JFileChooser c){mark(c,"approve");return "Save"+id;}
 public String getDialogTitle(JFileChooser c){mark(c,"title");return "Folder"+id;}
 public void rescanCurrentDirectory(JFileChooser c){mark(c,"rescan");}
 public void ensureFileIsVisible(JFileChooser c,File f){mark(c,f.getName());}`,
  List: `public int locationToIndex(JList c,Point p){mark(c,"at"+p.x+"/"+p.y);return p.y+id;}
 public Point indexToLocation(JList c,int n){mark(c,"location"+n);return new java.awt.Point(id,n*4);}
 public Rectangle getCellBounds(JList c,int a,int b){mark(c,"cell"+a+"/"+b);return new java.awt.Rectangle(id,a,9,b-a+1);}`,
  OptionPane: `public void selectInitialValue(JOptionPane c){mark(c,"initial");}
 public boolean containsCustomComponents(JOptionPane c){mark(c,"custom");return id==2;}`,
  PopupMenu: `public boolean isPopupTrigger(MouseEvent e){log.calls+=id+"/"+e.getX()+";";return super.isPopupTrigger(e)&&id==1;}`,
  SplitPane: `int divider=30;
 public void resetToPreferredSizes(JSplitPane c){mark(c,"reset");divider=12;}
 public void setDividerLocation(JSplitPane c,int x){mark(c,"move"+x);divider=x;}
 public int getDividerLocation(JSplitPane c){mark(c,"position");return divider+id;}
 public int getMinimumDividerLocation(JSplitPane c){mark(c,"min");return 4+id;}
 public int getMaximumDividerLocation(JSplitPane c){mark(c,"max");return 90-id;}
 public void finishedPaintingChildren(JSplitPane c,Graphics g){mark(c,"paint"+g.getColor().getBlue());}`,
  TabbedPane: `public int tabForCoordinate(JTabbedPane c,int x,int y){mark(c,"tab"+x+"/"+y);return x-y+id;}
 public Rectangle getTabBounds(JTabbedPane c,int n){mark(c,"bounds"+n);return new java.awt.Rectangle(n,2,id,9);}
 public int getTabRunCount(JTabbedPane c){mark(c,"runs");return 3+id;}`,
  Tree: `TreePath edit=new javax.swing.tree.TreePath("seed");boolean editing=false;
 public Rectangle getPathBounds(JTree c,TreePath p){mark(c,"bounds"+p.getPathCount());return new java.awt.Rectangle(1,2,id,4);}
 public TreePath getPathForRow(JTree c,int n){mark(c,"row"+n);return new javax.swing.tree.TreePath("row"+n+"/"+id);}
 public int getRowForPath(JTree c,TreePath p){mark(c,"path"+p.getPathCount());return p.getPathCount()+id;}
 public int getRowCount(JTree c){mark(c,"count");return 8+id;}
 public TreePath getClosestPathForLocation(JTree c,int x,int y){mark(c,"near"+x+"/"+y);return new javax.swing.tree.TreePath("near"+id);}
 public boolean isEditing(JTree c){mark(c,"active");return editing&&id==1;}
 public boolean stopEditing(JTree c){mark(c,"stop");editing=false;return id==2;}
 public void cancelEditing(JTree c){mark(c,"cancel");editing=false;}
 public void startEditingAtPath(JTree c,TreePath p){mark(c,"start"+p.getPathCount());edit=p;editing=true;}
 public TreePath getEditingPath(JTree c){mark(c,"editing");return edit;}`
};
const declarations = `${imports.map((t) => `import ${t};`).join("\n")}
class Trace {String calls="";}
class LocalView extends FileView {
 LocalView(){super();}
 public String getName(File f){return "local/"+f.getName();}
 public String getDescription(File f){return "Read "+f.getName();}
 public String getTypeDescription(File f){return f.getName().endsWith(".txt")?"text":"unknown";}
 public Icon getIcon(File f){return javax.swing.plaf.metal.MetalIconFactory.getCheckBoxIcon();}
 public Boolean isTraversable(File f){return !f.getName().endsWith(".txt");}
}
class EmptyView extends FileView {EmptyView(){super();}}
class Sized extends ComponentUI {int n=0;public Dimension getPreferredSize(JComponent c){n++;return new java.awt.Dimension(c.getWidth()+n,8);}}
${simple.map((r) => `class Plain${r} extends ${r}UI { Plain${r}(){super();} }`).join("\n")}
${groups
  .map(
    (r) => `class Observe${r} extends ${r}UI {
 Trace log;int id;Observe${r}(Trace t,int i){super();log=t;id=i;}
 void mark(JComponent c,String op){log.calls+=op+"/"+id+"/"+c.getWidth()+";";}
 ${callbacks[r]}
}
class Group${r} extends Multi${r}UI {void attach(${r}UI u){this.uis.addElement(u);}}`
  )
  .join("\n")}
class Buttons extends ObserveFileChooser {
 Buttons(){super(new Trace(),1);}
 public JButton getDefaultButton(JFileChooser c){return new javax.swing.JButton("Choose");}
}`;

function check(api: string, setup: string, expression: string) {
  componentDelegates.push({
    id: "component-delegate-" + api,
    api,
    setup,
    expression,
    section: "",
    batch: true,
    declarations
  });
}

const panel = "var c=new javax.swing.JPanel();c.setSize(14,8);";
for (const role of roles) {
  const construct = simple.includes(role)
    ? `new Plain${role}()`
    : `new Observe${role}(new Trace(),1)`;
  check(
    `${plaf}${role}UI.${role}UI()`,
    panel + `var u=${construct};var v=${construct};`,
    '(u!=v)+"/"+u.contains(c,13,7)+"/"+v.contains(c,14,7)+"/"+v.getBaseline(c,14,8)'
  );
}
for (const method of ["getPreferredSize", "getMinimumSize", "getMaximumSize"]) {
  check(
    `${plaf}ComponentUI.${method}(javax.swing.JComponent)`,
    panel + `var empty=new PlainComponent();var sized=new Sized();ComponentUI u=sized;`,
    `(empty.${method}(c)==null)+"/"+u.${method}(c).width+"/"+u.${method}(c).width+"/"+sized.n`
  );
}
const file = 'var f=new java.io.File("reports/day.txt");';
const view = "javax.swing.filechooser.FileView.";
check(
  view + "FileView()",
  file + "FileView a=new LocalView();FileView b=new EmptyView();",
  'a.getName(f)+"/"+(b.getName(f)==null)'
);
for (const method of [
  "getName",
  "getTypeDescription",
  "getIcon",
  "getDescription",
  "isTraversable"
]) {
  check(
    `${view}${method}(java.io.File)`,
    file + "FileView v=new EmptyView();FileView local=new LocalView();",
    `(v.${method}(f)==null)+"/"+local.${method}(f)${method === "getIcon" ? ".getIconWidth()" : ""}`
  );
}
// Exercise each call once through the abstract UI and once through the
// concrete multiplexer. The first path invokes only the auxiliary delegate.
function operation(
  role: string,
  method: string,
  tail = "",
  args = "",
  result: string | { after: string } = "value",
  before = ""
) {
  const type = "J" + role;
  const signature =
    role === "PopupMenu" ? "java.awt.event.MouseEvent" : "javax.swing." + type + tail;
  const setup = `var log=new Trace();var a=new Observe${role}(log,1);var b=new Observe${role}(log,2);var c=new javax.swing.${type}();c.setSize(37,19);`;
  for (const multi of [false, true]) {
    const api =
      plaf +
      (multi ? "multi.Multi" : "") +
      role +
      "UI." +
      method +
      "(" +
      signature +
      ")";
    const receiver = multi
      ? `var u=new Group${role}();u.attach(a);u.attach(b);`
      : `${role}UI u=b;`;
    const call = `u.${method}(${role === "PopupMenu" ? "e" : "c" + args})`;
    const action = typeof result === "string" ? "var value=" + call + ";" : call + ";";
    const expression = typeof result === "string" ? result : result.after;
    check(
      api,
      setup + receiver + before + action,
      expression ? `(${expression})+"/"+log.calls` : "log.calls"
    );
  }
}

operation("ComboBox", "setPopupVisible", ",boolean", ",true", {
  after: 'a.shown+"/"+b.shown'
});
operation("ComboBox", "isPopupVisible", "", "", "value", "u.setPopupVisible(c,true);");
operation("ComboBox", "isFocusTraversable");
operation("OptionPane", "selectInitialValue", "", "", { after: "" });
operation("OptionPane", "containsCustomComponents");
operation(
  "PopupMenu",
  "isPopupTrigger",
  "",
  "",
  "value",
  "var e=new java.awt.event.MouseEvent(c,501,789,0,12,17,2,true,1);"
);
operation("FileChooser", "getAcceptAllFileFilter", "", "", "value.getDescription()");
operation(
  "FileChooser",
  "getFileView",
  "",
  "",
  '(value==a.view)+"/"+value.getName(f)',
  file
);
operation("FileChooser", "getApproveButtonText");
operation("FileChooser", "getDialogTitle");
operation("FileChooser", "rescanCurrentDirectory", "", "", { after: "" });
operation(
  "FileChooser",
  "ensureFileIsVisible",
  ",java.io.File",
  ",f",
  { after: "" },
  file
);
check(
  plaf + "FileChooserUI.getDefaultButton(javax.swing.JFileChooser)",
  "FileChooserUI u=new ObserveFileChooser(new Trace(),1);var c=new javax.swing.JFileChooser();FileChooserUI custom=new Buttons();",
  '(u.getDefaultButton(c)==null)+"/"+custom.getDefaultButton(c).getText()'
);
operation("List", "locationToIndex", ",java.awt.Point", ",new java.awt.Point(7,4)");
operation("List", "indexToLocation", ",int", ",7", 'value.x+"/"+value.y');
operation("List", "getCellBounds", ",int,int", ",3,7", 'value.x+"/"+value.height');
operation("TabbedPane", "tabForCoordinate", ",int,int", ",17,4");
operation("TabbedPane", "getTabBounds", ",int", ",5", 'value.x+"/"+value.width');
operation("TabbedPane", "getTabRunCount");
operation("SplitPane", "resetToPreferredSizes", "", "", {
  after: 'a.divider+"/"+b.divider'
});
operation("SplitPane", "setDividerLocation", ",int", ",55", {
  after: 'a.divider+"/"+b.divider'
});
operation(
  "SplitPane",
  "getDividerLocation",
  "",
  "",
  "value",
  "u.setDividerLocation(c,41);"
);
operation("SplitPane", "getMinimumDividerLocation");
operation("SplitPane", "getMaximumDividerLocation");
operation(
  "SplitPane",
  "finishedPaintingChildren",
  ",java.awt.Graphics",
  ",g",
  { after: "" },
  "var g=new java.awt.image.BufferedImage(3,2,2).getGraphics();g.setColor(new java.awt.Color(12,30,55));"
);
const path = 'var p=new javax.swing.tree.TreePath("top").pathByAddingChild("leaf");';
const editing = path + "u.startEditingAtPath(c,p);";
const pathType = ",javax.swing.tree.TreePath";
operation("Tree", "getRowCount");
operation("Tree", "getPathBounds", pathType, ",p", "value.width", path);
operation("Tree", "getRowForPath", pathType, ",p", "value", path);
operation("Tree", "getPathForRow", ",int", ",4", "value.getLastPathComponent()");
operation(
  "Tree",
  "getClosestPathForLocation",
  ",int,int",
  ",9,7",
  "value.getLastPathComponent()"
);
operation("Tree", "isEditing", "", "", "value", editing);
operation("Tree", "stopEditing", "", "", 'value+"/"+a.editing+"/"+b.editing', editing);
operation(
  "Tree",
  "cancelEditing",
  "",
  "",
  { after: 'a.editing+"/"+b.editing' },
  editing
);
operation(
  "Tree",
  "startEditingAtPath",
  pathType,
  ",p",
  { after: '(a.edit==p)+"/"+(b.edit==p)' },
  path
);
operation("Tree", "getEditingPath", "", "", "value==p", editing);
