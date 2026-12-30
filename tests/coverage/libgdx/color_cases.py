"""RGBA mutation, float rounding, ownership and actual packed color encodings."""
import re
from pathlib import Path
import json
OWNER='com.badlogic.gdx.graphics.Color'


def fixtures():
    base='Color a=new Color(0.2f,0.4f,0.6f,0.8f); '
    for args,sig in [('', ''),('0x12345678','int'),('1.5f,-2,0.6f,0.8f','float,float,float,float'),('new Color(0.2f,0.4f,0.6f,0.8f)',OWNER)]:
        for field in ['r','g','b','a']:
            yield f'<init>({sig})',f'return new Color({args}).{field};'
    yield f'<init>({OWNER})','Color a=new Color(1,0,0,1); Color b=new Color(a); a.r=0; return b.r;'
    for field in ['r','g','b','a']:
        yield field,base+f'a.{field}=1.123456789f; return a.{field};'
    for method,variants in [('set', [('new Color(0.7f,0.3f,0.1f,0.9f)',OWNER),('new Color(0.7f,0.3f,0.1f,0.9f),2',OWNER+',float'),('1.5f,-2,0.3f,0.7f','float,float,float,float'),('0x12345678','int')]),('mul',[('0.5f','float'),('new Color(0.7f,0.3f,0.1f,0.9f)',OWNER),('2,-1,0.5f,0.3f','float,float,float,float')]),('add',[('new Color(0.7f,0.3f,0.1f,0.9f)',OWNER),('2,-1,0.5f,0.3f','float,float,float,float')]),('sub',[('new Color(0.7f,0.3f,0.1f,0.9f)',OWNER),('2,-1,0.5f,0.3f','float,float,float,float')]),('lerp',[('new Color(0.7f,0.3f,0.1f,0.9f),0.3f',OWNER+',float'),('0.7f,0.3f,0.1f,0.9f,0.3f','float,float,float,float,float')]),('premultiplyAlpha',[('','')]),('clamp',[('','')])]:
        for args,sig in variants:
            for field in ['r','g','b','a']:
                yield f'{method}({sig})',base+f'a.{method}({args}); return a.{field};'
            yield f'{method}({sig})',base+f'return a.{method}({args})==a ? 1:0;'
    yield 'clamp()',base+'a.r=2; a.g=-2; a.clamp(); return a.r*10+a.g;'
    yield 'cpy()',base+'Color b=a.cpy(); a.set(0,0,0,0); return b.toString();'
    for method in ['hashCode','toFloatBits','toIntBits','toString']:
        for color in ['new Color()', 'new Color(0.2f,0.4f,0.6f,0.8f)','new Color(1,1,1,1)']:
            yield method+'()',f'return {color}.{method}();'
    for other in ['new Color(0.2f,0.4f,0.6f,0.8f)','new Color(0.200001f,0.4f,0.6f,0.8f)','new Color()','null','new Vector2()']:
        yield 'equals(java.lang.Object)',base+f'return a.equals({other})?1:0;'
    for name in ['rgb565','rgba4444','rgb888','rgba8888','argb8888']:
        count=3 if name in ('rgb565','rgb888') else 4
        args=['0.2f','0.4f','0.6f','0.8f'][:count]
        yield f'{name}({OWNER})',base+f'return Color.{name}(a);'
        yield f'{name}('+','.join(['float']*count)+')',f'return Color.{name}('+','.join(args)+');'
    for channels in ('18,52,86,120','0,1,2,255','255,255,255,255'):
        yield 'toFloatBits(int,int,int,int)',f'return NumberUtils.floatToRawIntBits(Color.toFloatBits({channels}));'
    for method,params,args in [('alpha','float','0.3f'),('luminanceAlpha','float,float','0.3f,0.7f'),('toIntBits','int,int,int,int','18,52,86,120'),('toFloatBits','float,float,float,float','0.2f,0.4f,0.6f,0.8f')]:
        yield f'{method}({params})',f'return Color.{method}({args});'
    for name in ['rgb565','rgba4444','rgb888','rgba8888','argb8888','abgr8888']:
        for packed in ['0','-1','0x12345678']:
            for field in ['r','g','b','a']:
                yield f'{name}ToColor({OWNER},int)',base+f'Color.{name}ToColor(a,{packed}); return a.{field};'
    for text in ['"#12345678"','"abcdef"','"ABCDEF12"']:
        yield 'valueOf(java.lang.String)',f'return Color.valueOf({text}).toString();'
        yield f'valueOf(java.lang.String,{OWNER})',base+f'return Color.valueOf({text},a)==a ? a.toString() : "wrong-object";'
    for text in ['null','"not-hex"','"12"']:
        yield 'valueOf(java.lang.String)',f'try {{ Color.valueOf({text}); return -1; }} catch(Exception e) {{ return 7; }}'


def cases():
    # Constants are mutable Color instances: inspect components and copy isolation.
    names=json.loads(Path(__file__).with_name('color_inventory.json').read_text())
    for name in names:
        if name=='WHITE_FLOAT_BITS':yield OWNER,name,'Color.'+name
        else:
            for field in ['r','g','b','a']:
                yield OWNER,name,f'Color.{name}.{field}'
    for index,(sig,_) in enumerate(fixtures()):yield OWNER,sig,f'colorCase{index}()'


def helpers(language):
    output=[]
    for index,(_,body) in enumerate(fixtures()):
        if language=='java':output.append(f'static Object colorCase{index}() {{ {body} }}')
        else:
            body=re.sub(r'\bColor ([a-z]\w*)=',r'const \1=',body)
            body=re.sub(r'(?<=\d)f\b','',body).replace('catch(Exception e)','catch(e)').replace('(null)', '(null as any)')
            output.append(f'function colorCase{index}(): any {{ {body} }}')
    return '\n'.join(output)+'\n'
