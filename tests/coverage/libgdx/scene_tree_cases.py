"""Scene2D trees: node order, rows, selection ranges, hover and icon drawing."""
from pathlib import Path
from label_cases import UI, ts
from nine_patch_cases import BATCH
from draw_cases import LOG, PLAIN

ROOT = Path(__file__).resolve().parents[3]
S = 'com.badlogic.gdx.scenes.scene2d.'
TREE, NODE, STYLE, SKIN = UI+'Tree', UI+'Tree$Node', UI+'Tree$TreeStyle', UI+'Skin'
ACTOR, ARRAY, OBJECT = S+'Actor', 'com.badlogic.gdx.utils.Array', 'java.lang.Object'
ART = ('var plus=new BaseDrawable(); plus.setMinSize(6,8); var minus=new BaseDrawable(); minus.setMinSize(7,5); '
       'var mark=new BaseDrawable(); mark.setMinSize(3,3); var style=new TreeStyle(plus,minus,mark); ')
NODES = ('var a=item("a",20,10); var b=item("b",30,12); var c=item("c",25,14); var d=item("d",40,9); var e=item("e",15,11); ')
# a > (b > d, c), e
FULL = NODES + 'a.add(b); a.add(c); b.add(d); '
OPEN = 'var tree=new Tree<TreeItem,String>(style); ' + FULL + 'tree.add(a); tree.add(e); '
START = ART + OPEN
SIZED = 'a.expandAll(); tree.setSize(120,90); tree.layout(); '
ROWS = 'return rows(tree);'


def structure():
    for expr in ('tree.getSelection().getMultiple()', 'tree.getIndentSpacing()', 'tree.getYSpacing()', 'tree.getWidth()'):
        yield TREE, f'<init>({STYLE})', START + f'return {expr};'
    for extra, args in ((',java.lang.String', ',"wide"'), ('', '')):
        yield TREE, f'<init>({SKIN}{extra})', (ART + 'var wide=new TreeStyle(mark,mark,null); var skin=new Skin(); skin.add("default",style); '
               f'skin.add("wide",wide); var tree=new Tree<TreeItem,String>(skin{args}); return tree.getIndentSpacing();')
    for expr in ('tree.getStyle()==style', 'tree.getRootNodes().size', 'tree.getNodes()==tree.getRootNodes()',
                 'tree.getClickListener().isOver()', 'tree.getSelectedNode()==null', 'tree.getSelectedValue()==null',
                 'tree.getOverNode()==null', 'tree.getOverValue()==null', 'tree.getSelection().size()'):
        yield TREE, expr.split('.')[1].split('=')[0].split('()')[0]+'()', START + f'return {expr};'
    yield TREE, 'getSelectedNode()', START + 'tree.getSelection().set(b); return tree.getSelectedNode()==b;'
    yield TREE, 'getSelectedValue()', START + 'tree.getSelection().set(b); return tree.getSelectedValue();'
    yield TREE, f'setOverNode({NODE})', START + 'tree.setOverNode(c); return tree.getOverValue();'
    yield TREE, 'getOverNode()', START + 'tree.setOverNode(c); return tree.getOverNode()==c;'
    yield TREE, 'getOverValue()', START + 'tree.setOverNode(e); return tree.getOverValue();'
    expands = ('', 'a.setExpanded(true);', 'a.setExpanded(true); b.setExpanded(true);', 'b.setExpanded(true); a.setExpanded(true);',
               'a.expandAll(); a.setExpanded(false);', 'a.expandAll(); b.setExpanded(false);')
    for edit in expands:
        yield NODE, 'setExpanded(boolean)', START + edit + ROWS
        for call, method in (('add(f)', 'add'), ('insert(0,f)', 'insert'), ('insert(1,f)', 'insert'), ('insert(2,f)', 'insert')):
            args = '('+NODE+')' if method == 'add' else '(int,'+NODE+')'
            for owner, target in ((TREE, 'tree'), (NODE, 'a')):
                yield owner, method+args, START + edit + f'var f=item("f",5,5); f.add(item("g",6,6)); f.setExpanded(true); {target}.{call}; ' + ROWS
            yield TREE, method+args, START + edit + f'var f=c; tree.{call}; ' + ROWS
            yield TREE, method+args, START + edit + f'var f=e; tree.{call}; ' + ROWS
            yield TREE, method+args, START + edit + f'var f=a; tree.add(item("z",3,3)); tree.{call}; ' + ROWS
        for node in 'abcde':
            yield TREE, f'remove({NODE})', START + edit + f'tree.remove({node}); ' + ROWS
            yield NODE, 'remove()', START + edit + f'{node}.remove(); return rows(tree)+a.getChildren().size;'
        yield NODE, f'remove({NODE})', START + edit + 'a.remove(b); a.remove(e); ' + ROWS
        yield NODE, 'clearChildren()', START + edit + 'a.clearChildren(); return rows(tree)+a.hasChildren();'
        yield NODE, 'updateChildren()', START + edit + 'a.getChildren().swap(0,1); a.updateChildren(); ' + ROWS
        yield TREE, 'updateRootNodes()', START + edit + 'tree.getRootNodes().swap(0,1); tree.updateRootNodes(); ' + ROWS
        yield NODE, f'setActor({ACTOR})', START + edit + 'var next=new Actor(); next.setName("next"); b.setActor(next); return rows(tree)+(b.getActor()==next);'
        for owner, target in ((TREE, 'tree'), (NODE, 'a')):
            yield owner, 'expandAll()', START + edit + f'{target}.expandAll(); return rows(tree)+e.isExpanded();'
            yield owner, 'collapseAll()', START + edit + f'{target}.collapseAll(); return rows(tree)+b.isExpanded();'
            yield owner, f'findExpandedValues({ARRAY})', START + edit + f'var values=new Array<String>(); {target}.findExpandedValues(values); return values.toString();'
        yield NODE, 'expandTo()', START + edit + 'd.expandTo(); return rows(tree)+d.isExpanded();'
        yield NODE, 'getTree()', START + edit + 'return (a.getTree()==tree)+","+(d.getTree()==tree)+","+(c.getTree()==null);'
        yield TREE, 'clearChildren(boolean)', START + edit + 'tree.getSelection().add(b); tree.setOverNode(b); tree.clearChildren(true); return rows(tree)+tree.getRootNodes().size+tree.getSelection().size()+(tree.getOverNode()==null);'
    for owner, target in ((TREE, 'tree'), (NODE, 'a')):
        yield owner, f'restoreExpandedValues({ARRAY})', START + f'var values=new Array<String>(); values.add("d"); values.add("q"); {target}.restoreExpandedValues(values); return rows(tree)+d.isExpanded();'
        for value in ('"a"', '"d"', '"e"', '"q"', 'null'):
            yield owner, f'findNode({OBJECT})', START + f'try {{ var hit={target}.findNode({value}); return hit==null ? "none" : hit.getActor().getName(); }} catch(Exception ex) {{ return ex.getMessage(); }}'


def nodes():
    base = NODES + 'a.add(b); b.add(c); '
    yield NODE, '<init>()', 'var n=new TreeItem(); return n.getActor()==null;'
    yield NODE, '<init>()', 'var n=new TreeItem(); n.add(new TreeItem()); return n.getChildren().size;'
    yield NODE, f'<init>({ACTOR})', 'var x=new Actor(); return new TreeItem(x).getActor()==x;'
    yield NODE, f'<init>({ACTOR})', 'try { new TreeItem(null); } catch(Exception ex) { return ex.getMessage(); } return "accepted";'
    for expr in ('a.getActor().getName()', 'b.getParent()==a', 'a.getParent()==null', 'a.getChildren().get(0)==b', 'a.hasChildren()', 'c.hasChildren()',
                 'c.getLevel()', 'a.getLevel()', 'a.isExpanded()', 'a.getIcon()==null', 'a.getValue()', 'a.getHeight()', 'a.isSelectable()'):
        yield NODE, expr.split('.')[1].split('()')[0]+'()', base + f'return {expr};'
    yield NODE, 'getTree()', base + 'return a.getTree()==null;'
    yield NODE, 'remove()', base + 'b.remove(); return a.getChildren().size;'
    yield NODE, 'setSelectable(boolean)', base + 'a.setSelectable(false); return a.isSelectable();'
    yield NODE, f'setIcon({S}utils.Drawable)', base + 'var icon=new BaseDrawable(); a.setIcon(icon); return a.getIcon()==icon;'
    yield NODE, 'getIcon()', base + 'a.setIcon(new BaseDrawable()); a.setIcon(null); return a.getIcon()==null;'
    for value in ('"next"', 'null'):
        yield NODE, f'setValue({OBJECT})', base + f'a.setValue({value}); return a.getValue()=={value};'
    yield NODE, f'addAll({ARRAY})', base + 'var list=new Array<TreeItem>(); list.add(d); list.add(e); a.addAll(list); return a.getChildren().size+e.getLevel();'
    for left in 'abd':
        for right in ('a', 'c', 'd', 'null'):
            for name in ('isAscendantOf', 'isDescendantOf'):
                yield NODE, f'{name}({NODE})', base + f'try {{ return ""+{left}.{name}({right}); }} catch(Exception ex) {{ return ex.getMessage(); }}'


def layout():
    icons = 'var icon=new BaseDrawable(); icon.setMinSize(9,16); a.setIcon(icon); d.setIcon(icon); '
    boxes = 'var box=new Container(); box.size(33,21); box.setName("box"); c.setActor(box); '
    edits = ('', icons, boxes, icons+boxes, 'tree.setPadding(3);', 'tree.setPadding(3,5);', 'tree.setIndentSpacing(11);',
             'tree.setYSpacing(9);', icons+'tree.setIconSpacing(5,8);')
    methods = {'tree.setPadding(3);': 'setPadding(float)', 'tree.setPadding(3,5);': 'setPadding(float,float)',
               'tree.setIndentSpacing(11);': 'setIndentSpacing(float)', 'tree.setYSpacing(9);': 'setYSpacing(float)',
               icons+'tree.setIconSpacing(5,8);': 'setIconSpacing(float,float)'}
    for edit in edits:
        for expand in ('', 'a.expandAll();'):
            run = START + edit + expand
            yield TREE, 'getPrefWidth()', run + 'return tree.getPrefWidth();'
            yield TREE, 'getPrefHeight()', run + 'return tree.getPrefHeight();'
            yield TREE, methods.get(edit, 'layout()'), run + 'tree.setSize(120,90); tree.layout(); ' + ROWS
            yield NODE, 'getHeight()', run + 'tree.layout(); return a.getHeight()*1000+c.getHeight();'
            for y in (120, 89, 77, 60, 40, 2, -40):
                yield TREE, 'getNodeAt(float)', run + f'tree.setSize(120,90); tree.layout(); var hit=tree.getNodeAt({y}); return hit==null ? "none" : hit.getValue();'
    for name in ('Indent', 'Y'):
        yield TREE, f'get{name}Spacing()', START + f'tree.set{name}Spacing(13); return tree.get{name}Spacing();'
    yield TREE, 'invalidate()', START + 'tree.getPrefWidth(); a.getActor().setWidth(99); tree.invalidate(); return tree.getPrefWidth();'
    yield TREE, 'invalidate()', START + 'tree.getPrefWidth(); a.getActor().setWidth(99); return tree.getPrefWidth();'
    yield TREE, f'setStyle({STYLE})', START + 'style.plusOver=mark; tree.setIndentSpacing(0); minus.setMinWidth(21); tree.setStyle(style); return tree.getIndentSpacing();'
    yield TREE, f'setStyle({STYLE})', START + 'var alt=new TreeStyle(minus,plus,null); tree.setStyle(alt); return tree.getStyle()==alt;'


def pointer(kind, x, y, name, extra=''):
    return (f'var {name}=new InputEvent(); {name}.setType(Type.{kind}); {name}.setTouchFocus(false); '
            f'{name}.setStageX({x}); {name}.setStageY({y}); {extra}tree.fire({name}); ')


def click(x, y, name):
    return pointer('touchDown', x, y, name+'0') + pointer('touchUp', x, y, name+'1')


def clicks():
    picked = 'return picked(tree);'
    base = START + SIZED + 'var keys=new KeyTrace(); '
    # Rows from the top: a, b, d, c, e.
    ys = (82, 68, 54, 38, 22)
    for i, y in enumerate(ys):
        for edit in ('', 'b.setSelectable(false);', 'tree.getSelection().setMultiple(false);'):
            for x in (2, 14, 60):
                run = base + edit + click(x, y, 'p')
                yield TREE, 'getClickListener()', run + 'keys.close(); return picked(tree)+rows(tree);'
        for key in ('59', '129'):
            for first in (1, 3):
                run = base + click(80, ys[first], 'p') + f'keys.key({key},true); ' + click(80, y, 'q') + click(80, ys[4-i], 'r')
                yield TREE, 'getSelection()', run + 'keys.close(); ' + picked
        both = base + click(80, ys[0], 'p') + click(80, ys[2], 'q') + 'keys.key(129,true); keys.key(59,true); ' + click(80, y, 'r')
        yield TREE, 'getSelection()', both + 'keys.close(); ' + picked
    cancel = base + 'tree.addListener(new CancelChanges()); ' + click(80, ys[1], 'p')
    yield TREE, 'getSelection()', cancel + 'keys.close(); ' + picked
    yield TREE, 'getSelection()', base + pointer('touchDown', 80, ys[1], 'p') + pointer('touchUp', 80, ys[2], 'q') + 'keys.close(); ' + picked
    over = 'return tree.getOverNode()==null ? "none" : tree.getOverValue();'
    for y in (*ys, 200):
        yield TREE, 'getOverValue()', START + SIZED + pointer('mouseMoved', 20, y, 'p') + over
        yield TREE, 'getOverNode()', START + SIZED + pointer('enter', 20, y, 'p', 'p.setPointer(-1); ') + over
    for actor in ('null', 'tree', 'a.getActor()', 'new Actor()'):
        yield TREE, 'getOverNode()', START + SIZED + 'tree.setOverNode(b); ' + pointer('exit', 20, 30, 'p', f'p.setPointer(-1); p.setRelatedActor({actor}); ') + over


def drawing():
    style = ('var style=new TreeStyle(drawArt(t,6,8),drawArt(t,7,5),drawArt(t,3,3)); style.over=drawArt(t,4,4); style.background=drawArt(t,5,5); '
             'style.plusOver=drawArt(t,8,8); style.minusOver=drawArt(t,9,9); ')
    base = PLAIN + 'viewTrace.desktop(); ' + style + OPEN + 's.addActor(tree); a.setIcon(drawArt(t,10,7)); c.setIcon(drawArt(t,11,3)); '
    end = 'tree.draw(batch,0.5f); viewTrace.restore(); ' + LOG
    for expand in ('', 'a.expandAll();'):
        for edit in ('', 'tree.setColor(1,1,1,0.5f); a.getActor().setColor(1,0.5f,1,0.5f);', 'tree.getSelection().add(a); tree.setOverNode(a);',
                     'tree.setOverNode(b); tree.getSelection().add(c);', 'style.background=null; style.over=null; style.selection=null; tree.setOverNode(a);',
                     'tree.setCullingArea(new Rectangle(0,40,120,30));', 'tree.setCullingArea(new Rectangle(0,200,120,30));',
                     'tree.setTransform(false); tree.setPadding(3,5); tree.setYSpacing(7);'):
            yield TREE, f'draw({BATCH},float)', base + expand + 'tree.setBounds(9,5,100,90); tree.validate(); ' + edit + end
    for x in (-60, -1, 0):
        yield TREE, f'draw({BATCH},float)', base + f'tree.setBounds({x},5,100,90); tree.validate(); tree.setOverNode(a); ' + end


def fixtures():
    for part in (structure, nodes, layout, clicks, drawing):
        yield from part()


def type_checks():
    yield TREE, '@type', 'sceneTreeType()'
    yield NODE, '@type', 'sceneNodeType()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'sceneTreeCase{i}()'


def convert(body):
    body = (ts(body).replace('<TreeItem,String>', '<TreeItem,string>').replace('new Array<String>', 'new GdxArray<string>')
            .replace('new Array<TreeItem>', 'new GdxArray<TreeItem>').replace('catch(Exception ex)', 'catch(ex)')
            .replace('ex.getMessage()', '(ex as Error).message'))
    return body.replace('new CancelChanges()', '{handle: (e: Event) => { e.cancel(); return true; }}')


def helpers(language):
    java = language == 'java'
    if java:
        yield ('static TreeItem item(String name,float w,float h) { var actor=new Actor(); actor.setName(name); actor.setSize(w,h); '
               'var node=new TreeItem(actor); node.setValue(name); return node; }\n')
        yield ('static String rows(Tree<TreeItem,String> tree) { String text=""; for (int i=0;i<tree.getChildren().size;i++) { var a=tree.getChildren().get(i); '
               'text+=a.getName()+":"+Math.round(a.getX()*100)+","+Math.round(a.getY()*100)+";"; } return text; }\n')
        yield ('static String picked(Tree<TreeItem,String> tree) { String text=""; var items=tree.getSelection().toArray(); '
               'for (int i=0;i<items.size;i++) text+=items.get(i).getValue(); var last=tree.getSelection().getLastSelected(); return text+"/"+(last==null ? "" : last.getValue()); }\n')
        yield (f'static Object sceneTreeType() {{ {START} Object wide=tree; Object other=new Group(); if (!(wide instanceof Tree) || other instanceof Tree) return false; '
               'Tree alias=(Tree)wide; alias.setYSpacing(8); return tree.getYSpacing(); }\n')
        yield (f'static Object sceneNodeType() {{ {NODES} Object wide=a; Object other=new Group(); if (!TreeTypes.isNode(wide) || TreeTypes.isNode(other)) return false; '
               'var alias=TreeTypes.item(wide); alias.setExpanded(true); return a.isExpanded(); }\n')
    else:
        yield ('function item(name:string,w:number,h:number) { const actor=new Actor(); actor.setName(name); actor.setSize(w,h); '
               'const node=new TreeItem(actor); node.setValue(name); return node; }\n')
        yield ('function rows(tree:Tree<TreeItem,string>) { let text=""; for (let i=0;i<tree.getChildren().size;i++) { const a=tree.getChildren().get(i); '
               'text+=a.getName()+":"+Math.round(a.getX()*100)+","+Math.round(a.getY()*100)+";"; } return text; }\n')
        yield ('function picked(tree:Tree<TreeItem,string>) { let text=""; const items=tree.getSelection().toArray(); '
               'for (let i=0;i<items.size;i++) text+=items.get(i).getValue(); const last=tree.getSelection().getLastSelected(); return text+"/"+(last==null ? "" : last.getValue()); }\n')
        yield (f'function sceneTreeType() {{ {convert(START)} const wide:unknown=tree; if (!ClassReflection.isInstance(Tree,wide) || ClassReflection.isInstance(Tree,new Group())) return false; '
               'const alias=wide as Tree<TreeItem,string>; alias.setYSpacing(8); return tree.getYSpacing(); }\n')
        yield (f'function sceneNodeType() {{ {convert(NODES)} const wide:unknown=a; if (!TreeTypes.isNode(wide) || TreeTypes.isNode(new Group())) return false; '
               'const alias=TreeTypes.item(wide); alias.setExpanded(true); return a.isExpanded(); }\n')
    for i, (_, _, body) in enumerate(fixtures()):
        yield (f'static Object sceneTreeCase{i}() {{ {body} }}\n' if java else f'function sceneTreeCase{i}() {{ {convert(body)} }}\n')


def imports(directory):
    """Tree.Node is abstract upstream, so both clients use a concrete subclass."""
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/TreeItem.java').write_text('''package probes;
import com.badlogic.gdx.scenes.scene2d.Actor;
import com.badlogic.gdx.scenes.scene2d.ui.Tree;
public class TreeItem extends Tree.Node<TreeItem,String,Actor> {
    public TreeItem() {}
    public TreeItem(Actor actor) { super(actor); }
}
''')
    # The Java frontend does not parse `instanceof Tree.Node`.
    (directory/'fixture/TreeTypes.java').write_text('''package probes;
import com.badlogic.gdx.scenes.scene2d.ui.Tree;
public class TreeTypes {
    public static boolean isNode(Object value) { return value instanceof Tree.Node; }
    public static TreeItem item(Object value) { return (TreeItem)value; }
}
''')
    (directory/'trees.ts').write_text(f'import {{Actor,Node}} from "{ROOT}/modules/gdx/scene.c";\nimport {{ClassReflection}} from "{ROOT}/modules/gdx/contracts.c";\n' + '''
export interface TreeItem extends Node<TreeItem,string,Actor> {}
export const TreeItem: {new(actor?:Actor|null):TreeItem} = Node as any;
export class TreeTypes {
    static isNode(value:unknown){ return ClassReflection.isInstance(Node,value); }
    static item(value:unknown){ return value as TreeItem; }
}
''')
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.TreeItem trees.ts\nprobes.TreeTypes trees.ts\n')
    return f'import probes.TreeItem;\nimport probes.TreeTypes;\nimport {TREE};\n', 'import {TreeItem,TreeTypes} from "./trees.ts";\n'
