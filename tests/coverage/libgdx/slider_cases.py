"""Compare Slider through real Scene2D listener dispatch and keyboard state."""
import re
from control_cases import UI, INTERPOLATION

OWNER = UI+'Slider'
STYLE = OWNER+'$SliderStyle'
SKIN = UI+'Skin'
PREFIX = '<init>(float,float,float,boolean,'
ART = ('var bg=new BaseDrawable(); bg.setPadding(5); bg.setMinSize(12,12); '
       'var knob=new BaseDrawable(); knob.setMinSize(10,10); var style=new SliderStyle(bg,knob); ')
START = ART+'var p=new Slider(0,100,1,false,style); p.setSize(120,24); '
KEYS = 'var keys=new KeyTrace(); '


def send(kind, x, y=12, pointer=0, button=0, name='e'):
    return (f'var {name}=new InputEvent(); {name}.setType(Type.{kind}); {name}.setTouchFocus(false); '
            f'{name}.setPointer({pointer}); {name}.setButton({button}); {name}.setStageX({x}); {name}.setStageY({y}); p.fire({name}); ')


def fixtures():
    for vertical, suffix in [('true','vertical'),('false','horizontal')]:
        direct = ART+f'var p=new Slider(0,100,1,{vertical},style); '
        skin = ART+f'var skin=new Skin(); skin.add("default-{suffix}",style); skin.add("accent",new SliderStyle(knob,bg)); '
        for arg, extra in [('', ''), (',"accent"', ',java.lang.String')]:
            setup = skin + f'var p=new Slider(0,100,1,{vertical},skin{arg}); '
            yield PREFIX+SKIN+extra+')',setup+'return p.getStyle().knob==knob;'
        for expr in ('p.getWidth()', 'p.getHeight()', 'p.isVertical()'):
            yield PREFIX+STYLE+')',direct+'return '+expr+';'
        for pos in (-20,10,50,62,110,135):
            body = direct + KEYS + 'p.setSize(120,120); ' + send('touchDown',pos if vertical=='false' else 12,pos if vertical=='true' else 12)
            yield PREFIX+STYLE+')',body+'keys.close(); return p.getValue();'
    yield 'getStyle()',START+'return p.getStyle()==style;'
    yield 'getSnapToValues()',START+'return p.getSnapToValues()==null;'
    yield 'getSnapToValuesThreshold()',START+'return p.getSnapToValuesThreshold();'
    for setup, sig in [('p.setSnapToValues(5,values);','float,float[]'),('p.setSnapToValues(values,5);','float[],float')]:
        base=START+'var values=new float[]{40,50,73}; '+setup
        yield 'getSnapToValues()',base+'var snap=p.getSnapToValues(); return snap==values;'
        yield 'getSnapToValuesThreshold()',base+'return p.getSnapToValuesThreshold();'
        for key in (-1,59,60):
            for pos in (45,55,56,66,87):
                run=base+KEYS+(f'keys.key({key},true); ' if key!=-1 else '')+send('touchDown',pos)
                yield 'setSnapToValues('+sig+')',run+'keys.close(); return p.getValue();'
    yield 'setSnapToValues(float,float[])',START+'try { p.setSnapToValues(2,new float[]{}); } catch (Exception e) { return e.getMessage(); } return "accepted";'
    for pct in ('-1','0','0.2f','0.5f','0.75f','1','2'):
        call=f'p.setVisualPercent({pct}); return p.getValue();'
        yield 'setVisualPercent(float)',START+call
        yield 'setVisualInterpolationInverse('+INTERPOLATION+')',START+'p.setVisualInterpolationInverse(Interpolation.pow2In); '+call
    for button in (-1,0,1):
        for actual in (0,1,2):
            run=START+KEYS+f'p.setButton({button}); '+send('touchDown',47,button=actual)
            yield 'setButton(int)',run+'keys.close(); return p.isDragging();'
    down=START+KEYS+send('touchDown',27,pointer=2)
    for kind in ('touchDown','touchUp','touchDragged'):
        for pointer in (1,2):
            run=down+send(kind,76,pointer=pointer,name='f')
            yield 'isDragging()',run+'keys.close(); return p.isDragging();'
            yield PREFIX+STYLE+')',run+'keys.close(); return p.getValue();'
    for pointer in (-1,0):
        enter=START+send('enter',9,pointer=pointer)
        for edit in ('',send('exit',9,pointer=pointer,name='f')):
            yield 'isOver()',enter+edit+'return p.isOver();'


def type_checks():
    yield OWNER,'@type','sliderIdentity()'


def cases():
    yield from type_checks()
    for i,(method,_) in enumerate(fixtures()):
        yield OWNER,method,f'sliderCase{i}()'


def helpers(language):
    if language=='java':
        yield f'static Object sliderIdentity() {{ {START} Object wide=p; Object other=new ProgressBar(0,100,1,false,style); if (!(wide instanceof Slider) || other instanceof Slider) return false; var alias=(Slider)wide; alias.setVisualPercent(0.5f); return p.getValue()==50; }}\n'
    else:
        yield f'function sliderIdentity() {{ {START} const wide:unknown=p; const other=new ProgressBar(0,100,1,false,style); if (!ClassReflection.isInstance(Slider,wide) || ClassReflection.isInstance(Slider,other)) return false; const alias=wide as Slider; alias.setVisualPercent(0.5); return p.getValue()==50; }}\n'
    for i,(_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object sliderCase{i}() {{ {body} }}\n'
        else:
            body=re.sub(r'(?<=\d)f\b','',body)
            body=re.sub(r'new float\[\]\{([^}]*)\}',r'[\1]',body)
            body=body.replace('catch (Exception e)','catch (e)').replace('e.getMessage()', '(e as Error).message')
            yield f'function sliderCase{i}() {{ {body} }}\n'
