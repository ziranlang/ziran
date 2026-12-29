"""Label metrics, mutable text and bitmap draw submissions compared with libGDX."""
import re
import bitmap_cases as bitmap
from control_cases import UI

OWNER=UI+'Label'
STYLE=OWNER+'$LabelStyle'
SKIN=UI+'Skin'
STRING='java.lang.String'
TEXT='java.lang.CharSequence'
JUSTIFY='com.badlogic.gdx.utils.Justify'
FONT='var trace=new TextureTrace(); trace.prepare(); '+bitmap.TEXT+'d.descent=-2; '
BASE=FONT+'var style=new LabelStyle(font,Color.RED); '
START=BASE+'var label=new Label("ABA",style); '
NAMED=BASE+('var skin=new Skin(); skin.add("default",style); skin.add("title",new LabelStyle(font,Color.BLUE)); '
            'skin.add("face",font,BitmapFont.class); skin.add("accent",Color.GREEN); ')


def text_cases():
    for value in ('null','""','"BA"','"ABA"','"A B"','"A\\nB"'):
        for expr in ('getWidth()', 'getHeight()', 'getText().size'):
            yield f'<init>({TEXT},{STYLE})',BASE+f'var label=new Label({value},style); return label.{expr};'
        yield f'setText({TEXT})',START+f'label.validate(); label.setText({value}); return label.needsLayout();'
        result = 'label.getText().toString().indexOf("\\n")' if '\\n' in value else 'label.getText().toString()'
        yield f'setText({TEXT})',START+f'label.setText({value}); return {result};'
        if value!='null':
            yield f'textEquals({TEXT})',START+f'return label.textEquals({value});'
    for value in (-123,0,47):
        for edit in ('',f'label.setText({value});',f'label.setText({value}); label.setText("AB");'):
            yield 'setText(int)',START+edit+f'return label.setText({value});'
        yield 'setText(int)',START+f'label.setText({value}); return label.getText().toString();'
    yield 'getText()',START+'var old=label.getText(); label.setText("A"); old.append("B"); return label.toString();'
    for edit in ('','label.setName("heading");'):
        yield 'toString()',START+edit+'return label.toString();'
    yield 'getStyle()',START+'return label.getStyle()==style;'
    yield f'setStyle({STYLE})',START+'var alt=new LabelStyle(font,Color.BLUE); label.setStyle(alt); return label.getStyle()==alt;'
    for style in ('null','new LabelStyle()'):
        yield f'setStyle({STYLE})',START+'try { label.setStyle('+style+'); } catch(Exception e) { return e.getMessage(); } return "accepted";'
    for edit in ('','label.invalidate();'):
        yield 'invalidate()',START+'label.validate(); label.getText().append("AB"); '+edit+'return label.getPrefWidth();'


def metrics():
    for align in (1,2,4,8,16,18,26):
        for args,sig in [(str(align),'int'),('12,'+str(align),'int,int')]:
            body=START+f'label.setAlignment({args}); '
            yield f'setAlignment({sig})',body+'return label.getLineAlign();'
            yield 'getLabelAlign()',body+'return label.getLabelAlign();'
            yield 'getLineAlign()',body+'return label.getLineAlign();'
    for method,sig,args in [('setFontScale','float','2'),('setFontScale','float,float','0.5f,3'),
                            ('setFontScaleX','float','1.25f'),('setFontScaleY','float','0.5f')]:
        run=START+f'label.{method}({args}); '
        for expr in ('label.getPrefWidth()', 'label.getPrefHeight()', 'font.getScaleX()', 'font.getScaleY()'):
            yield f'{method}({sig})',run+'label.layout(); return '+expr+';'
        for axis in ('X','Y'):
            yield f'getFontScale{axis}()',run+f'return label.getFontScale{axis}();'
    for mode in ('None','AllLinesByGlyph','WrappedLinesBySpace'):
        setup=START+f'label.setJustify(Justify.{mode}); '
        yield 'getJustify()',setup+'return label.getJustify().ordinal();'
        yield f'setJustify({JUSTIFY})',setup+'return label.getJustify()==Justify.'+mode+';'
    for wrap in ('true','false'):
        for bg in ('','var bg=new BaseDrawable(); bg.setPadding(2,3,4,5); bg.setMinSize(40,16); style.background=bg; '):
            run=START+bg+f'label.setText("A B A B"); label.setSize(31,50); label.setWrap({wrap}); '
            yield 'getWrap()',run+'return label.getWrap();'
            yield 'setWrap(boolean)',run+'return label.getPrefHeight();'
            for prop in ('Width','Height'):
                yield 'getPref'+prop+'()',run+f'return label.getPref{prop}();'
            for expr in ('width','height','glyphCount','runs.size'):
                yield 'layout()',run+f'label.layout(); return label.getGlyphLayout().{expr};'
            for value,sig in [('true','boolean'),('false','boolean'),('"."',STRING),('null',STRING)]:
                yield f'setEllipsis({sig})',run+f'label.setEllipsis({value}); label.layout(); return label.getGlyphLayout().glyphCount;'
    yield 'getGlyphLayout()',START+'var layout=label.getGlyphLayout(); label.layout(); return layout.glyphCount;'
    for text in ('ABA','A B','A\\nB'):
        for align in (1,10,20):
            run=START+f'label.setText("{text}"); label.setAlignment({align}); label.setBounds(4,7,45,37); var batch=trace.batch(new Color()); label.draw(batch,0.5f); '
            for expr in ('trace.count','trace.vertices[0]','trace.vertices[1]','trace.vertices[2]'):
                yield 'draw('+bitmap.BATCH+',float)',run+'return '+expr+';'


def style_fonts():
    for widget,field in [('Label','font'), ('List','font'), ('SelectBox','font'),
                         ('TextButton','font'), ('TextField','font'),
                         ('TextField','messageFont'), ('Window','titleFont')]:
        name=widget+'Style'
        owner=UI+widget+'$'+name
        setup=FONT+f'var original=new {name}(); '
        if widget=='SelectBox':
            setup+='original.scrollStyle=new ScrollPaneStyle(); original.listStyle=new ListStyle(); '
        yield owner,field,setup+f'return original.{field}==null;'
        setup+=f'original.{field}=font; var copied=new {name}(original); original.{field}=null; '
        yield owner,field,setup+f'return copied.{field}==font;'
        yield owner,field,setup+f'font.setColor(Color.BLUE); return copied.{field}.getColor().toString();'


def fixtures():
    yield from style_fonts()
    for method,body in (*text_cases(),*metrics()):
        yield OWNER,method,body
    yield SKIN,'getFont(java.lang.String)',NAMED+'return skin.getFont("face")==font;'
    for extra,sig in [('', ''),(',"title"',','+STRING),(',"face",Color.BLUE',','+STRING+','+bitmap.COLOR),(',"face","accent"',','+STRING+','+STRING)]:
        setup=NAMED+f'var label=new Label("AB",skin{extra}); '
        for expr in ('label.getStyle().fontColor.toString()','label.getPrefWidth()'):
            yield OWNER,f'<init>({TEXT},{SKIN}{sig})',setup+'return '+expr+';'
        body=NAMED+f'var table=new Table(skin); var cell=table.add("AB"{extra}); '
        for expr in ('table.getPrefWidth()','table.getPrefHeight()', 'cell.hasActor()'):
            yield UI+'Table',f'add({TEXT}{sig})',body+'return '+expr+';'


def type_checks():
    yield OWNER,'@type','labelIdentity()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'labelCase{i}()'


def ts(body):
    return re.sub(r'(?<=\d)f\b','',body).replace('catch(Exception e)','catch(e)').replace('e.getMessage()','(e as Error).message').replace('.class','')


def helpers(language):
    if language=='java':
        yield f'static Object labelIdentity() {{ {START} Object wide=label; Object other=new Actor(); if (!(wide instanceof Label) || other instanceof Label) return false; var alias=(Label)wide; alias.setText("B"); return label.textEquals("B"); }}\n'
    else:
        yield f'function labelIdentity() {{ {ts(START)} const wide:unknown=label; if (!ClassReflection.isInstance(Label,wide) || ClassReflection.isInstance(Label,new Actor())) return false; const alias=wide as Label; alias.setText("B"); return label.textEquals("B"); }}\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object labelCase{i}() {{ {body} }}\n'
        else:
            yield f'function labelCase{i}() {{ {ts(body)} }}\n'
