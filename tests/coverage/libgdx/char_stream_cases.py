"""CharArray as a reader and a writer."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
OWNER = 'com.badlogic.gdx.utils.CharArray'


def cases():
    for text in range(3):
        for plan in ('1,1,1,-1', '103,102,150', '2101,1', '102,400,102,300,150', '502,103,502,150', '302,599,1', '120,600'):
            yield OWNER, 'reader()', f'CharStreamProbe.read({text},"{plan}")'
        for size in (0, 1, 4, 40):
            yield OWNER, 'readFrom(java.io.Reader)', f'CharStreamProbe.fill({text},{size},-9)'
            yield OWNER, 'readFrom(java.lang.Readable)', f'CharStreamProbe.fill({text},{size},-8)'
            for count in (-1, 0, 1, 5, 60):
                yield OWNER, 'readFrom(java.io.Reader,int)', f'CharStreamProbe.fill({text},{size},{count})'
        for target in range(3):
            yield OWNER, 'appendTo(java.lang.Appendable)', f'CharStreamProbe.send({text},{target})'
    for step in range(8):
        yield OWNER, 'writer()', f'CharStreamProbe.write({step})'


def helpers(language):
    return ()


JAVA = r'''package probes;
import com.badlogic.gdx.utils.CharArray;
import java.io.*;
public class CharStreamProbe {
    static CharArray make(int text) { return new CharArray(new String[] {"", "some words", "\u00e9\ud83d\ude00z"}[text]); }
    static String show(char[] data, int count) { String out = ""; for (int i = 0; i < count; i++) out += data[i] == 0 ? "_" : data[i] < 128 ? "" + data[i] : "<" + (int)data[i] + ">"; return out; }
    static String kind(Exception e) { return "!" + e.getClass().getSimpleName(); }
    // 100+n reads n units, 200x reads past the target, 300+n skips n, 400 marks and 500+n resets.
    public static String read(int text, String steps) {
        int[] plan = java.util.Arrays.stream(steps.split(",")).mapToInt(Integer::parseInt).toArray();
        String out = "";
        try {
            Reader reader = make(text).reader();
            out += reader.markSupported();
            for (int step : plan) {
                char[] target = new char[60];
                if (step == 1) out += reader.read() + ";";
                else if (step == -1) { reader.close(); out += reader.ready(); }
                else if (step == 400) reader.mark(0);
                else if (step == 599) out += reader.skip(-3) + ";";
                else if (step == 600) out += reader.read(target, 5, 0) + ";";
                else if (step > 2000) out += reader.read(target, 58, 3) + ";";
                else if (step > 500) { reader.reset(); out += reader.read(target, 0, step - 500) + show(target, 2) + ";"; }
                else if (step >= 300) out += reader.skip(step - 300) + ";";
                else out += reader.read(target, 1, step - 100) + show(target, 60) + reader.ready() + ";";
            }
        } catch (Exception e) { out += kind(e); }
        return out;
    }
    static Reader source(int size) {
        return new Reader() {
            int at = 0;
            public int read(char[] into, int offset, int length) {
                if (at == size) return -1;
                int count = Math.min(Math.min(length, 7), size - at);
                for (int i = 0; i < count; i++) into[offset + i] = (char)('a' + at++ % 26);
                return count;
            }
            public void close() {}
        };
    }
    public static String fill(int text, int size, int count) {
        try {
            CharArray array = make(text);
            int read = count == -9 ? array.readFrom(source(size)) : count == -8 ? array.readFrom((Readable)source(size)) : array.readFrom(source(size), count);
            return read + ":" + array + ":" + array.size;
        } catch (Exception e) { return kind(e); }
    }
    public static String send(int text, int target) {
        try {
            Appendable out = target == 0 ? new StringWriter() : target == 1 ? make(1).writer() : new Appendable() {
                String held = "";
                public Appendable append(CharSequence value) { held += value + "|"; return this; }
                public Appendable append(CharSequence value, int start, int end) { return append(value.subSequence(start, end)); }
                public Appendable append(char value) { return append("" + value); }
                public String toString() { return held; }
            };
            make(text).appendTo(out);
            return target == 1 ? "sent" : out.toString();
        } catch (Exception e) { return kind(e); }
    }
    public static String write(int step) {
        try {
            CharArray array = make(1);
            Writer writer = array.writer();
            if (step == 0) writer.write(65601);
            if (step == 1) writer.write("text");
            if (step == 2) writer.write("a longer text", 2, 6);
            if (step == 3) writer.write(new char[] {'x', 'y'});
            if (step == 4) writer.write(new char[] {'x', 'y', 'z'}, 1, 2);
            if (step == 5) { writer.append("part", 1, 3); writer.append("s"); }
            if (step == 6) { writer.close(); writer.flush(); writer.write("still"); }
            if (step == 7) writer.write("short", 2, 9);
            return array.toString();
        } catch (Exception e) { return kind(e); }
    }
}
'''

TS = r'''
const TEXTS=["","some words","\u00e9\ud83d\ude00z"];
function make(text:number):CharArray { return new CharArray(TEXTS[text]); }
function letters(data:number[],count:number):string { let out=""; for(let i=0;i<count;i++) out+=data[i]===0 ? "_" : data[i]<128 ? String.fromCharCode(data[i]) : "<"+data[i]+">"; return out; }
function zeros(count:number):number[] { const out:number[]=[]; while(out.length<count) out.push(0); return out; }
function source(size:number):any {
    let at=0;
    return {read(into:any,offset:number,length:number):number {
        if(at===size) return -1;
        const count=Math.min(length,7,size-at);
        for(let i=0;i<count;i++) into[offset+i]=97+at++%26;
        return count;
    }};
}
export class CharStreamProbe {
    static read(text:number,steps:string):string {
        const plan=steps.split(",").map(Number);
        let out="";
        try {
            const reader=make(text).reader();
            out+=reader.markSupported();
            for(let i=0;i<plan.length;i++) {
                const step=plan[i], target=zeros(60);
                if(step===1) out+=reader.read()+";";
                else if(step===-1) { reader.close(); out+=reader.ready(); }
                else if(step===400) reader.mark(0);
                else if(step===599) out+=reader.skip(-3)+";";
                else if(step===600) out+=reader.read(target,5,0)+";";
                else if(step>2000) out+=reader.read(target,58,3)+";";
                else if(step>500) { reader.reset(); out+=reader.read(target,0,step-500)+letters(target,2)+";"; }
                else if(step>=300) out+=reader.skip(step-300)+";";
                else out+=reader.read(target,1,step-100)+letters(target,60)+reader.ready()+";";
            }
        } catch(e:any) { out+="!"+e.name; }
        return out;
    }
    static fill(text:number,size:number,count:number):string {
        try {
            const array=make(text), read=count<-7 ? array.readFrom(source(size)) : array.readFrom(source(size),count);
            return read+":"+array.toString()+":"+array.size;
        } catch(e:any) { return "!"+e.name; }
    }
    static send(text:number,target:number):string {
        let held="";
        const out:any=target===1 ? make(1).writer() : target===0 ? {write(data:any,offset:number,count:number){ for(let i=offset;i<offset+count;i++) held+=String.fromCharCode(data[i]); }} : {append(value:any){ held+=value+"|"; return this; }};
        make(text).appendTo(out);
        return target===1 ? "sent" : held;
    }
    static write(step:number):string {
        try {
            const array=make(1), writer=array.writer();
            if(step===0) writer.write(65601);
            if(step===1) writer.write("text");
            if(step===2) writer.write("a longer text",2,6);
            if(step===3) writer.write([120,121]);
            if(step===4) writer.write([120,121,122],1,2);
            if(step===5) { writer.append("part",1,3); writer.append("s"); }
            if(step===6) { writer.close(); writer.flush(); writer.write("still"); }
            if(step===7) writer.write("short",2,9);
            return array.toString();
        } catch(e:any) { return "!"+e.name; }
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/CharStreamProbe.java').write_text(JAVA)
    (directory/'charstreamprobe.ts').write_text(f'import {{CharArray}} from "{ROOT}/modules/gdx/arrays.c";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.CharStreamProbe charstreamprobe.ts\n')
    return 'import probes.CharStreamProbe;\n', 'import {CharStreamProbe} from "./charstreamprobe.ts";\n'
