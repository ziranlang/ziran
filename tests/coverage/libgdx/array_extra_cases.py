"""Boolean storage and UTF-16 CharArray functional reference programs."""
import re


def fixtures():
    owner='com.badlogic.gdx.utils.BooleanArray'
    base='BooleanArray a=new BooleanArray(true,2); a.add(true,false); '
    rows=[
        ('<init>()','BooleanArray a=new BooleanArray(); return a.items.length;'),
        ('<init>(int)','BooleanArray a=new BooleanArray(3); return a.items.length;'),
        ('<init>(boolean,int)','BooleanArray a=new BooleanArray(false,3); return a.ordered?1:a.items.length;'),
        ('<init>(BooleanArray)',base+'BooleanArray b=new BooleanArray(a); a.set(0,false); return b.get(0)?1:0;'),
        ('<init>(boolean[])','boolean[] source=new boolean[]{true,false}; BooleanArray a=new BooleanArray(source); source[0]=false; return a.get(0)?a.size:0;'),
        ('<init>(boolean,boolean[],int,int)','BooleanArray a=new BooleanArray(false,new boolean[]{false,true,false},1,2); return a.get(0)?a.size:0;'),
        ('items',base+'a.items[1]=true; return a.get(1)?1:0;'),
        ('size',base+'a.size=1; a.add(true); return a.size;'),
        ('ordered',base+'a.ordered=false; a.add(true); a.removeIndex(0); return a.get(0)?1:0;'),
        ('add(boolean)',base+'a.add(true); return a.get(2)?a.size:0;'),
        ('add(boolean,boolean)',base+'return a.get(0)?a.size:0;'),
        ('add(boolean,boolean,boolean)',base+'a.add(true,false,true); return a.get(4)?a.size:0;'),
        ('add(boolean,boolean,boolean,boolean)',base+'a.add(false,true,false,true); return a.get(5)?a.size:0;'),
        ('get(int)',base+'return a.get(1)?1:0;'),
        ('set(int,boolean)',base+'a.set(0,false); return a.get(0)?1:0;'),
        ('insert(int,boolean)',base+'a.insert(1,true); return (a.get(1)?10:0)+(a.get(2)?1:0)+a.size;'),
        ('insertRange(int,int)',base+'a.insertRange(0,2); return (a.get(2)?10:0)+(a.get(3)?1:0)+a.size;'),
        ('swap(int,int)',base+'a.swap(0,1); return a.get(1)?1:0;'),
        ('replaceFirst(boolean,boolean)',base+'return a.replaceFirst(true,false)?(a.get(0)?10:1):0;'),
        ('replaceAll(boolean,boolean)',base+'a.add(true); return a.replaceAll(true,false)*10+(a.get(2)?1:0);'),
        ('removeIndex(int)',base+'boolean value=a.removeIndex(0); return (value?10:0)+a.size;'),
        ('removeRange(int,int)',base+'a.add(true,false); a.removeRange(1,2); return a.size*10+(a.get(1)?1:0);'),
        ('removeAll(BooleanArray)',base+'BooleanArray b=BooleanArray.with(new boolean[]{true,true}); return a.removeAll(b)?a.size:9;'),
        ('pop()',base+'return a.pop()?9:a.size;'),
        ('peek()',base+'return a.peek()?9:a.size;'),
        ('first()',base+'return a.first()?a.size:9;'),
        ('notEmpty()',base+'return a.notEmpty()?1:0;'),
        ('isEmpty()',base+'a.clear(); return a.isEmpty()?1:0;'),
        ('clear()',base+'a.clear(); return a.items[0]?a.size:9;'),
        ('shrink()',base+'return a.shrink()==a.items?1:0;'),
        ('ensureCapacity(int)',base+'boolean[] old=a.items; a.ensureCapacity(5); return old==a.items?0:a.items.length;'),
        ('setSize(int)',base+'a.clear(); a.setSize(2); return a.items[0]?a.size:0;'),
        ('reverse()',base+'a.reverse(); return a.get(1)?1:0;'),
        ('truncate(int)',base+'a.truncate(1); return a.size;'),
        ('toArray()',base+'boolean[] out=a.toArray(); a.set(0,false); return out[0]?1:0;'),
        ('hashCode()',base+'return a.hashCode();'),
        ('equals(java.lang.Object)',base+'return a.equals(new BooleanArray(a))?1:0;'),
        ('equals(java.lang.Object)',base+'BooleanArray b=new BooleanArray(a); b.set(0,false); return a.equals(b)?1:0;'),
        ('with(boolean[])','return BooleanArray.with(new boolean[]{true,false,true}).size;'),
    ]
    for method,source in [('addAll(BooleanArray)','new BooleanArray(a)'),('addAll(BooleanArray,int,int)','new BooleanArray(a),1,1'),('addAll(boolean[])','new boolean[]{false,true}'),('addAll(boolean[],int,int)','new boolean[]{false,true,false},1,1')]:
        rows.append((method,base+f'a.addAll({source}); return a.size*10+(a.get(a.size-1)?1:0);'))
    for signature,body in rows:
        signature=signature.replace('BooleanArray','com.badlogic.gdx.utils.BooleanArray')
        yield owner,signature,body
    owner='com.badlogic.gdx.utils.CharArray'
    base='CharArray a=new CharArray(" á😀Z "); '
    rows=[
        ('<init>(java.lang.String)',base+'return a.capacity()*100+a.length();'),
        ('<init>(java.lang.CharSequence)','CharSequence text="á😀"; CharArray a=new CharArray(text); return a.length();'),
        ('length()',base+'return a.length();'),('capacity()',base+'return a.capacity();'),
        ('charAt(int)',base+'return (int)a.charAt(3);'),
        ('toString()',base+'return a.toString();'),
        ('toString(java.lang.String)',base+'return utf16Units(a.toString("|"));'),
        ('substring(int)',base+'return a.substring(2);'),
        ('substring(int,int)',base+'return a.substring(2,4);'),
        ('subSequence(int,int)',base+'return a.subSequence(1,4).toString();'),
        ('toStringAndClear()',base+'String text=a.toStringAndClear(); return text+":"+a.size;'),
        ('toCharArray()',base+'char[] out=a.toCharArray(); out[0]=(char)42; return (int)a.get(0);'),
        ('toCharArray(int,int)',base+'return a.toCharArray(2,4).length;'),
        ('getChars(char[])',base+'char[] out=new char[12]; return a.getChars(out)==out ? (int)out[1] : -1;'),
        ('getChars(char[])',base+'return a.getChars(null).length;'),
        ('getChars(int,int,char[],int)',base+'char[] out=new char[5]; a.getChars(1,4,out,1); return (int)out[1];'),
        ('startsWith(java.lang.String)',base+'return a.startsWith(" á")?1:0;'),
        ('endsWith(java.lang.String)',base+'return a.endsWith("Z ")?1:0;'),
        ('contains(java.lang.String)',base+'return a.contains("😀")?1:0;'),
        ('indexOf(java.lang.String)',base+'return a.indexOf("😀");'),
        ('indexOf(java.lang.String,int)',base+'return a.indexOf(" ",1);'),
        ('lastIndexOf(java.lang.String)',base+'return a.lastIndexOf(" ");'),
        ('lastIndexOf(java.lang.String,int)',base+'return a.lastIndexOf(" ",2);'),
        ('indexOf(char,int)',base+'return a.indexOf((char)32,1);'),
        ('lastIndexOf(char,int)',base+'return a.lastIndexOf((char)32,2);'),
        ('setCharAt(int,char)',base+'a.setCharAt(1,(char)65); return a.toString();'),
        ('setLength(int)',base+'a.setLength(8); return (int)a.get(7);'),
        ('setLength(int)',base+'a.setLength(2); return a.toString();'),
        ('trim()',base+'return a.trim().toString();'),
        ('trimToSize()',base+'a.trimToSize(); return a.items.length;'),
        ('delete(int,int)',base+'return a.delete(2,4).toString();'),
        ('deleteCharAt(int)',base+'return a.deleteCharAt(1).toString();'),
        ('equalsString(java.lang.String)',base+'return a.equalsString(" á😀Z ")?1:0;'),
        ('equalsString(java.lang.String)',base+'return a.equalsString(null)?1:0;'),
        ('append(java.lang.String)',base+'return a.append("xy").toString();'),
        ('append(java.lang.String)',base+'return a.append((String)null).toString();'),
        ('append(java.lang.CharSequence)',base+'CharSequence text="xy"; return a.append(text).toString();'),
        ('append(java.lang.CharSequence,int,int)',base+'CharSequence text="wxyz"; return a.append(text,1,3).toString();'),
        ('append(java.lang.String,int,int)',base+'return a.append("wxyz",1,3).toString();'),
        ('append(char)',base+'return a.append((char)65).toString();'),
        ('append(boolean)',base+'return a.append(true).toString();'),
        ('append(char[])',base+'return a.append(new char[]{65,66}).toString();'),
        ('append(char[],int,int)',base+'return a.append(new char[]{65,66,67},1,2).toString();'),
        ('append(com.badlogic.gdx.utils.CharArray)',base+'return a.append(new CharArray("xy")).toString();'),
        ('append(com.badlogic.gdx.utils.CharArray,int,int)',base+'return a.append(new CharArray("wxyz"),1,3).toString();'),
        ('leftString(int)',base+'return utf16Units(a.leftString(3));'),('rightString(int)',base+'return utf16Units(a.rightString(3));'),('midString(int,int)',base+'return utf16Units(a.midString(2,2));'),
        ('wrap(char[])','char[] source=new char[]{65,66}; CharArray a=CharArray.wrap(source); source[0]=(char)90; return a.items==source ? (int)a.get(0) : -1;'),
        ('wrap(char[],int)','char[] source=new char[]{65,66,67}; CharArray a=CharArray.wrap(source,2); return a.size*100+(int)a.get(1);'),
    ]
    rows.extend([
        ('<init>(java.lang.CharSequence)', 'CharSequence text=new FixtureSequence("á😀"); CharArray a=new CharArray(text); return a.capacity()*100+a.length();'),
        ('append(java.lang.CharSequence)', base+'CharSequence text=new FixtureSequence("á😀"); return a.append(text).toString();'),
        ('append(java.lang.CharSequence,int,int)', base+'CharSequence text=new FixtureSequence("á😀Z"); return a.append(text,1,3).toString();'),
        ('append(java.lang.CharSequence,int,int)', base+'return a.append((CharSequence)null,-1,99).toString();'),
        ('<init>(java.lang.String)', 'try { new CharArray((String)null); return -1; } catch(Exception e) { return 7; }'),
        ('<init>(java.lang.CharSequence)', 'try { new CharArray((CharSequence)null); return -1; } catch(Exception e) { return 7; }'),
    ])
    for sig,body in rows:yield owner,sig,body

    for kind,nums in [('int',['0','-42','2147483647','-2147483648']),('long',['0L','-12345678901L','9007199254740991L'])]:
        for n in nums:
            for radix in (2,10,16,36):
                yield owner,f'numChars({kind},int)',f'return CharArray.numChars({n},{radix});'
            yield owner,f'numChars({kind},int)',f'try {{return CharArray.numChars({n},0);}} catch(Exception e) {{return -1;}}'
            for width in (0,4,18):
                for suffix in ('',',(char)95'):
                    sig='append('+kind+',int'+(',char' if suffix else '')+')'
                    yield owner,sig,base+f'return a.append({n},{width}{suffix}).toString();'
    for suffix in ('','L'):
        kind='long' if suffix else 'int'
        yield owner,f'append({kind},int)',f'return new CharArray().append(42{suffix},4).toString();'
    for haystack,needle in [('ÁbcáBC','áBc'),('Ábc','áBC'),('Σα','σα'),('ς','Σ'),('ß','ß'),('X😀','x😀'),('abc',''),('',''),('aaBA','aBa'),('xyz','abc')]:
        init=f'CharArray a=new CharArray("{haystack}"); '
        yield owner,'containsIgnoreCase(java.lang.String)',init+f'return a.containsIgnoreCase("{needle}");'
        for start in (-1,1,6,9):
            yield owner,'indexOfIgnoreCase(java.lang.String,int)',init+f'return a.indexOfIgnoreCase("{needle}",{start});'
        for kind,value in [('java.lang.String',f'"{needle}"'),(owner,f'new CharArray("{needle}")')]:
            yield owner,f'equalsIgnoreCase({kind})',init+f'return a.equalsIgnoreCase({value});'
    for entries in ('','"red"','"red",null,"á😀"'):
        init=base+f'var values=new String[]{{{entries}}}; '
        # Queue.iterator returns java.util.Iterator. ArrayIterator also implements
        # Iterable, which makes the Java overload ambiguous.
        queued='var words=new Queue<String>(); '+''.join(f'words.addLast(values[{i}]); ' for i in range(entries.count(',')+1 if entries else 0))
        for kind,setup,source in [('java.lang.Object[]','','values'),('java.lang.Iterable','var words=new Array<String>(values); ' if entries else 'var words=new Array<String>(); ','words'),
                                  ('java.util.Iterator',queued+'var cursor=words.iterator(); ','cursor')]:
            for sep in ('','," / "',',null'):
                name='appendWithSeparators' if sep else 'appendAll'
                sig=name+'('+kind+(',java.lang.String' if sep else '')+')'
                call='a.'+name+'('+source+sep+')'
                yield owner,sig,init+setup+f'return {call}.toString();'
                if source=='cursor':
                    yield owner,sig,init+setup+f'{call}; return cursor.hasNext();'
    yield owner,'appendAll(java.lang.Object[])',base+'return a.appendAll("tea",null,"hot").toString();'
    yield from character_inputs(owner)


def character_inputs(owner):
    # The JVM selects these overloads from the declared input types. Observe
    # every unit, even when a range ends between two halves of an emoji.
    for text in ('', 'xy', 'A😀é!'):
        init = f'CharArray a=new CharArray("{text}"); '
        for source in ('a', f'new CharArray("{text}")', 'new CharArray("different")',
                       f'"{text}"', 'null'):
            yield owner, 'equals(java.lang.Object)', init + f'Object value={source}; return a.equals(value);'
        for source in ('null', 'new FixtureSequence("α😀")', 'new CharArray("one")'):
            setup = init + f'Object value={source}; '
            for op in ('append', 'appendln', 'insert'):
                prefix, index = ('int,', '0,') if op == 'insert' else ('', '')
                yield owner, f'{op}({prefix}java.lang.Object)', setup + (
                    f'a.{op}({index}value); return utf16Units(a.toString());')
        for kind in ('StringBuilder', 'StringBuffer'):
            setup = init + f'var input=new {kind}("{text}"); '
            if kind == 'StringBuilder':
                yield owner, '<init>(java.lang.StringBuilder)', setup + (
                    'var b=new CharArray(input); return b.capacity()+":"+utf16Units(b.toString());')
            for op in ('append', 'appendln'):
                yield owner, f'{op}(java.lang.{kind})', setup + (
                    f'return utf16Units(a.{op}(input).toString());')
                for start, end in ((0, 0), (0, 2), (1, 3), (2, 4), (2, 1), (-1, 1)):
                    yield owner, f'{op}(java.lang.{kind},int,int)', setup + (
                        f'try {{return utf16Units(a.{op}(input,{start},{end}).toString());}} '
                        'catch(Exception e) {return "error:"+utf16Units(a.toString());}')
    for sep in ('""', '"😀"', '"::"', 'null'):
        yield owner, 'toString(java.lang.String)', (
            'CharArray a=CharArray.wrap(new char[]{0,55357,56832,65535,55296}); '
            f'return utf16Units(a.toString({sep}));')


def cases():
    for index,(owner,sig,_) in enumerate(fixtures()):yield owner,sig,f'arrayExtraCase{index}()'


def helpers(language):
    # A separator can split a surrogate pair. Compare all UTF-16 units
    # without lossy stdout replacement or collisions in a numeric checksum.
    if language == 'java':
        out = ['static String utf16Units(String text) { String units=""; for(int i=0;i<text.length();i++)units+="/"+(int)text.charAt(i); return units; }']
    else:
        out = ['function utf16Units(text: string): string { let units=""; for(let i=0;i<text.length;i++)units+="/"+text.charCodeAt(i); return units; }']
    out.append('static class FixtureSequence implements CharSequence { String text; FixtureSequence(String s) {text=s;} public int length() {return text.length();} public char charAt(int i) {return text.charAt(i);} public CharSequence subSequence(int a,int b) {return text.substring(a,b);} public String toString() {return text;} }' if language=='java' else 'class FixtureSequence { text: string; constructor(s: string) {this.text=s;} length(): number {return this.text.length;} charAt(i: number): number {return this.text.charCodeAt(i);} toString(): string {return this.text;} }')
    for index,(_,_,body) in enumerate(fixtures()):
        if language=='java':out.append(f'static Object arrayExtraCase{index}() {{ {body} }}')
        else:
            # TS accepts a structural CharSequence where Java uses its own builders.
            body = re.sub(r'new String(?:Builder|Buffer)\(', 'new FixtureSequence(', body)
            body = body.replace('Object value=', 'const value: unknown=').replace('var input=', 'const input=').replace('var b=', 'const b=')
            body=re.sub(r'(?<=\d)L\b','',body).replace('new Array<String>(', 'new GdxArray(')
            body=body.replace('new Queue<String>()','new Queue<string|null>()').replace('var values=', 'const values:(string|null)[]=').replace('var ', 'const ')
            body=re.sub(r'\((?:char|int|String|CharSequence)\)','',body)
            body=re.sub(r'new (?:char|boolean|String)\[\]\s*\{([^}]*)\}',r'[\1]',body)
            body=re.sub(r'new (?:char|boolean)\[(\d+)\]',r'new Array(\1).fill(0)',body)
            body=re.sub(r'\b(?:BooleanArray|CharArray|CharSequence|String|boolean|char\[\]|boolean\[\]) (\w+)=',r'let \1=',body)
            body=body.replace('catch(Exception e)', 'catch(e)').replace('new CharArray(null)', 'new CharArray(null as any)')
            out.append(f'function arrayExtraCase{index}(): any {{ {body} }}')
    return '\n'.join(out)+'\n'
