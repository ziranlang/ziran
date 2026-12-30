"""The LZMA package: file format, encoder, decoder, windows, match finder and range coder."""
import re
from pathlib import Path

from service_cases import simple, ts as service_ts

ROOT = Path(__file__).resolve().parents[3]
C = 'com.badlogic.gdx.utils.compression.'
LZMA, PROGRESS = C + 'Lzma', C + 'ICodeProgress'
WINDOW, TREE, OUTPUT = C + 'lz.InWindow', C + 'lz.BinTree', C + 'lz.OutWindow'
PACK, UNPACK, BASE = C + 'lzma.Encoder', C + 'lzma.Decoder', C + 'lzma.Base'
RANGE_OUT, RANGE_IN = C + 'rangecoder.Encoder', C + 'rangecoder.Decoder'
BITS_OUT, BITS_IN = C + 'rangecoder.BitTreeEncoder', C + 'rangecoder.BitTreeDecoder'
IN, OUT = 'java.io.InputStream', 'java.io.OutputStream'
CODE = f'Code({IN},{OUT},long,long,{PROGRESS})'
KINDS = ('zeros', 'steps', 'noise', 'words', 'mixed')


def attempt(body, before='var t=new LzmaProbe(); '):
    return before + 'try { ' + body + ' } catch(Exception e) { return t.log+LzmaProbe.kind(e); }'


def file_cases():
    for kind in KINDS:
        for size in (0, 1, 2, 3, 5, 40, 300, 5000, 20000):
            yield LZMA, f'compress({IN},{OUT})', attempt(f'var o=t.sink(); Lzma.compress(t.data("{kind}",{size}),o); return t.digest(o)+t.log;')
            # libGDX unpacks a packed empty stream without end: it has no size and no end mark.
            if size:
                yield LZMA, f'decompress({IN},{OUT})', attempt(f'var o=t.sink(); Lzma.compress(t.data("{kind}",{size}),o); var r=t.sink(); Lzma.decompress(t.again(o),r); return t.digest(r);')
    yield LZMA, f'decompress({IN},{OUT})', attempt('var o=t.sink(); Lzma.compress(t.data("words",300),o); Lzma.decompress(t.cut(o,40),t.sink()); return "whole";')
    for doc in ('', '5d00', '5d00008000', '5d0000800001020304', 'ff00008000' + '00' * 8 + '0000000000', '5d00000080' + '00' * 8 + '0000000000', '5d00008000' + '05' + '00' * 7 + '00ffffffffffffff', '5d00008000' + '00' * 8 + '0000000000'):
        yield LZMA, f'decompress({IN},{OUT})', attempt(f'var o=t.sink(); Lzma.decompress(t.hex("{doc}"),o); return t.digest(o);')
    yield LZMA, '<init>()', 'return new Lzma()!=null;'


def encoder_cases():
    setups = {'': 'SetAlgorithm(int)', 'SetDictionarySize(4096)': 'SetDictionarySize(int)', 'SetDictionarySize(1)': 'SetDictionarySize(int)', 'SetDictionarySize(100000)': 'SetDictionarySize(int)', 'SetNumFastBytes(5)': 'SetNumFastBytes(int)', 'SetNumFastBytes(273)': 'SetNumFastBytes(int)',
              'SetMatchFinder(0)': 'SetMatchFinder(int)', 'SetMatchFinder(2)': 'SetMatchFinder(int)', 'SetLcLpPb(0,2,0)': 'SetLcLpPb(int,int,int)', 'SetLcLpPb(8,4,4)': 'SetLcLpPb(int,int,int)', 'SetLcLpPb(4,0,4)': 'SetLcLpPb(int,int,int)', 'SetEndMarkerMode(true)': 'SetEndMarkerMode(boolean)'}
    for call, method in setups.items():
        setup = 'var e=t.encoder(); ' + (f'e.{call}; ' if call else '')
        for kind, size in (('steps', 200), ('noise', 700), ('words', 9000), ('mixed', 30000)):
            yield PACK, method, attempt(setup + f'var o=t.sink(); e.Code(t.data("{kind}",{size}),o,-1,-1,null); return t.digest(o);')
            yield UNPACK, f'Code({IN},{OUT},long)', attempt(setup + f'var o=t.sink(); e.WriteCoderProperties(o); e.Code(t.data("{kind}",{size}),o,-1,-1,null); return t.unpack(o,{-1 if "End" in call else size});')
    new = 'var e=t.encoder(); '
    for size in (0, 100, 4096, 20000):
        for of, method in ((PACK, CODE), (PROGRESS, 'SetProgress(long,long)')):
            yield of, method, attempt(new + f'var o=t.sink(); e.Code(t.data("words",{size}),o,-1,-1,t.progress()); return t.digest(o)+t.log;')
    yield PACK, CODE, attempt(new + 'var a=t.sink(); var b=t.sink(); e.Code(t.data("words",900),a,-1,-1,null); e.Code(t.data("words",900),b,-1,-1,null); return t.digest(a)+t.digest(b);')
    yield PACK, CODE, attempt(new + 'e.Code(t.broken(),t.sink(),-1,-1,null); return "coded";')
    yield PACK, f'CodeOneBlock(long[],long[],boolean[])', attempt(new + 'e.Code(t.data("words",900),t.sink(),-1,-1,null); return t.block(e);')
    yield PACK, f'CodeOneBlock(long[],long[],boolean[])', attempt(new + 'return t.block(e);')
    for method, values in (('SetAlgorithm', (0, 5)), ('SetDictionarySize', (0, 1, 536870912, 536870913, -1)), ('SetNumFastBytes', (4, 5, 273, 274)), ('SetMatchFinder', (-1, 0, 2, 3))):
        for value in values:
            yield PACK, f'{method}(int)', attempt(new + f'return e.{method}({value});')
    for values in ('-1,0,0', '9,0,0', '8,4,4', '3,5,2', '3,0,5', '3,-1,2', '3,0,-1'):
        yield PACK, 'SetLcLpPb(int,int,int)', attempt(new + f'var o=t.sink(); var done=e.SetLcLpPb({values}); e.WriteCoderProperties(o); return t.sent(o)+done;')
    for size in (1, 4096, 305419896):
        yield PACK, f'WriteCoderProperties({OUT})', attempt(new + f'e.SetDictionarySize({size}); var o=t.sink(); e.WriteCoderProperties(o); return t.sent(o);')
    yield PACK, '<init>()', attempt(new + 'var o=t.sink(); e.WriteCoderProperties(o); return t.sent(o);')
    for i, name in enumerate(('EMatchFinderTypeBT2', 'EMatchFinderTypeBT4', 'kNumLenSpecSymbols', 'kPropSize')):
        yield PACK, name, f'return LzmaProbe.constant({i});'


def decoder_cases():
    new = 'var d=t.decoder(); '
    for doc in ('', '5d000080', '5d00008000', 'ff00008000', 'e000000000', 'e100000000', '5d00000080', '0000001000'):
        yield UNPACK, 'SetDecoderProperties(byte[])', attempt(new + f'return d.SetDecoderProperties(LzmaProbe.parse("{doc}"));')
    yield UNPACK, '<init>()', attempt(new + 'return d.SetDecoderProperties(LzmaProbe.parse("5d00100000"));')
    yield UNPACK, f'Code({IN},{OUT},long)', attempt(new + 'return d.Code(t.hex("0000000000"),t.sink(),0);')
    # A match before the first byte, and a distance outside the dictionary.
    for doc in ('00ffffffffffffffffff', '00800000000000000000', '0041fefefefefefefefe'):
        yield UNPACK, f'Code({IN},{OUT},long)', attempt(new + f'd.SetDecoderProperties(LzmaProbe.parse("5d00100000")); var o=t.sink(); return d.Code(t.hex("{doc}"),o,9)+t.digest(o);')


def window_cases():
    new = 'var w=new InWindow(); w.Create(8,4,6); w.SetStream(t.data("steps",60)); w.Init(); '
    show = 'return LzmaProbe.window(w);'
    yield WINDOW, 'Init()', attempt(new + show)
    yield WINDOW, '<init>()', attempt('var w=new InWindow(); return w._pos+w._streamPos+w._blockSize+w._bufferOffset;')
    for sizes in ('8,4,6', '0,0,1', '3,3,0'):
        yield WINDOW, 'Create(int,int,int)', attempt(f'var w=new InWindow(); w.Create({sizes}); w.Create({sizes}); return w._blockSize+","+w._bufferBase.length;')
    yield WINDOW, 'Create(int,int,int)', attempt('var w=new InWindow(); w.Create(-3,1,1); return w._blockSize;')
    for steps in (1, 5, 13, 14, 15, 40, 58):
        moved = new + f'for(int i=0;i<{steps};i++) w.MovePos(); '
        yield WINDOW, 'MovePos()', attempt(moved + show)
        yield WINDOW, 'GetNumAvailableBytes()', attempt(moved + 'return w.GetNumAvailableBytes();')
        for index in (-1, 0, 1):
            yield WINDOW, 'GetIndexByte(int)', attempt(moved + f'return w.GetIndexByte({index});')
        for args in ('0,0,3', '-1,2,4', '0,1,20'):
            yield WINDOW, 'GetMatchLen(int,int,int)', attempt(moved + f'return w.GetMatchLen({args});')
    for field in ('_bufferBase', '_bufferOffset', '_blockSize', '_pos', '_streamPos'):
        yield WINDOW, field, attempt(new + 'for(int i=0;i<20;i++) w.MovePos(); return ' + ('LzmaProbe.list(w._bufferBase);' if field == '_bufferBase' else f'w.{field};'))
    yield WINDOW, 'ReduceOffsets(int)', attempt(new + 'w.MovePos(); w.MovePos(); w.ReduceOffsets(1); ' + show)
    yield WINDOW, 'MoveBlock()', attempt(new + 'for(int i=0;i<12;i++) w.MovePos(); w.MoveBlock(); ' + show)
    yield WINDOW, 'ReadBlock()', attempt(new + 'for(int i=0;i<12;i++) w.MovePos(); w.MoveBlock(); w.ReadBlock(); ' + show)
    yield WINDOW, 'ReadBlock()', attempt(new + 'w.ReadBlock(); ' + show)
    yield WINDOW, 'ReleaseStream()', attempt(new + 'w.ReleaseStream(); for(int i=0;i<30;i++) w.MovePos(); ' + show)
    yield WINDOW, f'SetStream({IN})', attempt('var w=new InWindow(); w.Create(8,4,6); w.SetStream(t.data("steps",3)); w.Init(); ' + show)
    yield WINDOW, 'Init()', attempt('var w=new InWindow(); w.Create(8,4,6); w.Init(); ' + show)
    make = 'var w=new BinTree(); w.SetType(%d); w.Create(%d,16,%d,8); w.SetStream(t.data("%s",%d)); w.Init(); var m=new int[80]; '
    for hashes in (2, 4):
        for history, longest, kind, size in ((64, 12, 'words', 400), (300, 32, 'steps', 200), (32, 8, 'mixed', 150)):
            new = make % (hashes, history, longest, kind, size)
            yield TREE, 'GetMatches(int[])', attempt(new + f'String all=""; for(int i=0;i<{size};i++) all+=LzmaProbe.pairs(m,w.GetMatches(m)); return all+LzmaProbe.window(w);')
            yield TREE, 'Skip(int)', attempt(new + 'w.Skip(20); w.Skip(1); return LzmaProbe.pairs(m,w.GetMatches(m))+LzmaProbe.window(w);')
            yield TREE, 'SetCutValue(int)', attempt(new + 'w.SetCutValue(2); w.Skip(60); return LzmaProbe.pairs(m,w.GetMatches(m))+LzmaProbe.pairs(m,w.GetMatches(m));')
            yield TREE, 'SetType(int)', attempt(new + 'w.Skip(30); return LzmaProbe.pairs(m,w.GetMatches(m));')
            yield TREE, 'MovePos()', attempt(new + 'w.Skip(3); w.MovePos(); w.MovePos(); return LzmaProbe.pairs(m,w.GetMatches(m))+LzmaProbe.window(w);')
            yield TREE, 'Init()', attempt(new + f'w.Skip(30); w.SetStream(t.data("{kind}",{size})); w.Init(); w.Skip(9); return LzmaProbe.pairs(m,w.GetMatches(m))+LzmaProbe.window(w);')
            yield TREE, 'Create(int,int,int,int)', attempt(new + 'return w._blockSize+","+w._bufferBase.length;')
    yield TREE, 'Create(int,int,int,int)', attempt('var w=new BinTree(); return w.Create(1073741800,1,1,1);')
    yield TREE, '<init>()', attempt('var w=new BinTree(); return w._pos+w._blockSize;')
    made = 'var o=t.sink(); var w=new OutWindow(); w.Create(%d); w.SetStream(o); w.Init(false); '
    put = 'for(int i=0;i<%d;i++) w.PutByte(LzmaProbe.octet(i*3)); '
    for size in (1, 5, 64):
        for count in (0, 1, 5, 12):
            new = made % size + put % count
            yield OUTPUT, 'PutByte(byte)', attempt(new + 'return t.sent(o);')
            yield OUTPUT, 'Flush()', attempt(new + 'w.Flush(); w.Flush(); return t.sent(o);')
            yield OUTPUT, 'GetByte(int)', attempt(new + 'return w.GetByte(0)+","+w.GetByte(1);')
            for args in ('0,3', '1,9', '3,0'):
                yield OUTPUT, 'CopyBlock(int,int)', attempt(new + f'w.CopyBlock({args}); w.Flush(); return t.sent(o);')
    new = made % 8 + put % 3
    yield OUTPUT, 'ReleaseStream()', attempt(new + 'w.ReleaseStream(); var sent=t.sent(o); w.PutByte(LzmaProbe.octet(1)); w.Flush(); return sent;')
    yield OUTPUT, f'SetStream({OUT})', attempt(new + 'var p=t.sink(); w.SetStream(p); w.PutByte(LzmaProbe.octet(9)); w.Flush(); return t.sent(o)+t.sent(p);')
    for solid in ('true', 'false'):
        yield OUTPUT, 'Init(boolean)', attempt(new + f'w.Init({solid}); w.PutByte(LzmaProbe.octet(9)); w.Flush(); return t.sent(o);')
    yield OUTPUT, 'Create(int)', attempt(new + 'w.Create(8); var a=w.GetByte(6); w.Create(9); return a+","+w.GetByte(6)+t.sent(o);')
    yield OUTPUT, '<init>()', attempt('var w=new OutWindow(); w.PutByte(LzmaProbe.octet(1)); return "put";')


def range_cases():
    new = 'var o=t.sink(); var c=new Encoder(); c.SetStream(o); c.Init(); var m=new short[70]; Encoder.InitBitModels(m); '
    code = 'for(int i=0;i<%d;i++) c.Encode(m,i%%7,(i*i/3)%%2); '
    end = 'c.FlushData(); return t.sent(o)+LzmaProbe.models(m);'
    for count in (0, 1, 9, 200, 1500):
        yield RANGE_OUT, 'Encode(short[],int,int)', attempt(new + code % count + end)
        yield RANGE_OUT, 'GetProcessedSizeAdd()', attempt(new + code % count + 'return c.GetProcessedSizeAdd();')
        yield RANGE_IN, 'DecodeBit(short[],int)', attempt(new + code % count + f'c.FlushData(); var d=t.reader(o); Decoder.InitBitModels(m); String all=""; for(int i=0;i<{count};i++) all+=d.DecodeBit(m,i%7); return all+LzmaProbe.models(m);')
    yield RANGE_OUT, 'Encode(short[],int,int)', attempt(new + 'c.Encode(m,70,1); return "coded";')
    for value, bits in ((0, 4), (5, 3), (-1, 32), (123456789, 27), (1, 0)):
        yield RANGE_OUT, 'EncodeDirectBits(int,int)', attempt(new + f'c.EncodeDirectBits({value},{bits}); ' + end)
        yield RANGE_IN, 'DecodeDirectBits(int)', attempt(new + f'c.EncodeDirectBits({value},{bits}); c.FlushData(); var d=t.reader(o); return d.DecodeDirectBits({bits});')
    yield RANGE_OUT, 'ShiftLow()', attempt(new + code % 30 + 'c.ShiftLow(); c.ShiftLow(); return t.sent(o)+c.GetProcessedSizeAdd();')
    yield RANGE_OUT, 'FlushData()', attempt(new + 'c.FlushData(); return t.sent(o)+c.GetProcessedSizeAdd();')
    yield RANGE_OUT, 'FlushStream()', attempt(new + 'c.FlushStream(); return t.log;')
    yield RANGE_OUT, 'Init()', attempt(new + code % 40 + 'c.Init(); return c.GetProcessedSizeAdd();')
    yield RANGE_OUT, 'ReleaseStream()', attempt(new + 'c.ReleaseStream(); c.FlushStream(); return "flushed";')
    yield RANGE_OUT, f'SetStream({OUT})', attempt(new + 'var p=t.sink(); c.SetStream(p); c.FlushData(); return t.sent(o)+t.sent(p);')
    yield RANGE_OUT, 'InitBitModels(short[])', attempt(new + 'return LzmaProbe.models(m);')
    yield RANGE_IN, 'InitBitModels(short[])', attempt('var m=new short[3]; Decoder.InitBitModels(m); return LzmaProbe.models(m);')
    yield RANGE_OUT, '<init>()', attempt('return new Encoder().GetProcessedSizeAdd();')
    yield RANGE_OUT, 'kNumBitPriceShiftBits', 'return Encoder.kNumBitPriceShiftBits;'
    for prob in (0, 1, 31, 500, 1024, 2047, 2048):
        yield RANGE_OUT, 'GetPrice0(int)', attempt(f'return Encoder.GetPrice0({prob});')
        yield RANGE_OUT, 'GetPrice1(int)', attempt(f'return Encoder.GetPrice1({prob});')
        for bit in (0, 1):
            yield RANGE_OUT, 'GetPrice(int,int)', attempt(f'return Encoder.GetPrice({prob},{bit});')
    yield RANGE_IN, 'Init()', attempt('var d=new Decoder(); d.SetStream(t.hex("0000000001")); d.Init(); return d.DecodeDirectBits(3);')
    yield RANGE_IN, 'Init()', attempt('var d=new Decoder(); d.SetStream(t.hex("00")); d.Init(); return d.DecodeDirectBits(3);')
    yield RANGE_IN, f'SetStream({IN})', attempt('var d=new Decoder(); d.SetStream(t.hex("0080000000")); d.Init(); return d.DecodeDirectBits(3);')
    yield RANGE_IN, 'ReleaseStream()', attempt('var d=new Decoder(); d.SetStream(t.hex("0000000001")); d.ReleaseStream(); d.Init(); return "read";')
    yield RANGE_IN, '<init>()', attempt('var d=new Decoder(); d.Init(); return "read";')
    for levels, symbols in ((1, (0, 1)), (3, (0, 5, 7)), (6, (1, 40, 63))):
        tree = new + f'var b=new BitTreeEncoder({levels}); b.Init(); '
        back = f'c.FlushData(); var d=t.reader(o); var r=new BitTreeDecoder({levels}); r.Init(); '
        yield BITS_OUT, 'Init()', attempt(tree + 'return b.GetPrice(1);')
        yield BITS_OUT, '<init>(int)', attempt(new + f'var b=new BitTreeEncoder({levels}); return b.GetPrice(0);')
        for symbol in symbols:
            twice = tree + f'b.%s(c,{symbol}); b.%s(c,{symbol}); '
            yield BITS_OUT, f'Encode({RANGE_OUT},int)', attempt(twice % (('Encode',) * 2) + end)
            yield BITS_OUT, f'ReverseEncode({RANGE_OUT},int)', attempt(twice % (('ReverseEncode',) * 2) + end)
            yield BITS_OUT, 'GetPrice(int)', attempt(twice % (('Encode',) * 2) + f'return b.GetPrice({symbol})+","+b.GetPrice(0);')
            yield BITS_OUT, 'ReverseGetPrice(int)', attempt(twice % (('ReverseEncode',) * 2) + f'return b.ReverseGetPrice({symbol})+","+b.ReverseGetPrice(0);')
            yield BITS_IN, f'Decode({RANGE_IN})', attempt(twice % (('Encode',) * 2) + back + 'return r.Decode(d)+","+r.Decode(d);')
            yield BITS_IN, f'ReverseDecode({RANGE_IN})', attempt(twice % (('ReverseEncode',) * 2) + back + 'return r.ReverseDecode(d)+","+r.ReverseDecode(d);')
            flat = new + f'BitTreeEncoder.ReverseEncode(m,2,c,{levels},{symbol}); '
            yield BITS_OUT, f'ReverseEncode(short[],int,{RANGE_OUT},int,int)', attempt(flat + end)
            yield BITS_OUT, 'ReverseGetPrice(short[],int,int,int)', attempt(flat + f'return BitTreeEncoder.ReverseGetPrice(m,2,{levels},{symbol});')
            yield BITS_IN, f'ReverseDecode(short[],int,{RANGE_IN},int)', attempt(flat + f'c.FlushData(); var d=t.reader(o); Decoder.InitBitModels(m); return BitTreeDecoder.ReverseDecode(m,2,d,{levels});')
        yield BITS_IN, 'Init()', attempt(new + back + 'return r.Decode(d);')
        yield BITS_IN, '<init>(int)', attempt(new + back + 'return r.ReverseDecode(d);')
    yield BASE, '<init>()', 'return new Base()!=null;'


def fixtures():
    yield from file_cases()
    yield from encoder_cases()
    yield from decoder_cases()
    yield from window_cases()
    yield from range_cases()


CHECKS = {LZMA: 'new Lzma()', WINDOW: 'new BinTree()', TREE: 'new BinTree()', OUTPUT: 'new OutWindow()', RANGE_OUT: 'new Encoder()', RANGE_IN: 'new Decoder()', BITS_OUT: 'new BitTreeEncoder(1)', BITS_IN: 'new BitTreeDecoder(1)', BASE: 'new Base()'}


def type_checks():
    for owner in CHECKS:
        yield owner, '@type', f'lzma{simple(owner)}Type()'
    yield PACK, '@type', 'LzmaProbe.packs()'
    yield UNPACK, '@type', 'LzmaProbe.unpacks()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'lzmaCase{i}()'


def ts(body):
    body = re.sub(r'new (?:int|short)\[(\d+)\]', r'LzmaProbe.zeros(\1)', body)
    body = re.sub(r'\bfor\(int i=', 'for(let i=', body).replace('String all=', 'let all=')
    body = body.replace('(i*i/3)%2', 'Math.trunc(i*i/3)%2')
    return service_ts(body)


def helpers(language):
    java = language == 'java'
    for owner, value in CHECKS.items():
        name = simple(owner)
        if java:
            yield f'static Object lzma{name}Type() {{ Object wide={value}; Object other=new Rectangle(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function lzma{name}Type() {{ const wide:unknown={value}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},new Rectangle()); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object lzmaCase{i}() {{ {body} }}\n' if java else f'function lzmaCase{i}():any {{ {ts(body)} }}\n'


JAVA = r'''package probes;
import com.badlogic.gdx.utils.compression.ICodeProgress;
import com.badlogic.gdx.utils.compression.lz.InWindow;
import com.badlogic.gdx.utils.compression.lzma.*;
import java.io.*;
public class LzmaProbe {
    public String log = "";
    public static String kind(Exception e) { return "!" + e.getClass().getSimpleName() + (e.getClass() == RuntimeException.class ? ":" + e.getMessage() : ""); }
    public static byte octet(int value) { return (byte)value; }
    static byte[] make(String kind, int size) {
        byte[] data = new byte[size];
        String words = "the quick brown fox jumps over the lazy dog; ";
        int seed = 7;
        for (int i = 0; i < size; i++) {
            seed = (seed * 1103 + 12345) % 65536;
            int value = 0;
            if (kind.equals("steps")) value = i * i / 5 % 11;
            if (kind.equals("noise")) value = seed / 7 % 256;
            if (kind.equals("words")) value = seed % 13 == 0 ? seed / 256 : words.charAt((i + i / 97 * 5) % words.length());
            if (kind.equals("mixed")) value = i / 500 % 3 == 0 ? seed / 9 % 256 : i / 500 % 3 == 1 ? i % 37 : 200 + seed % 3;
            data[i] = (byte)value;
        }
        return data;
    }
    public InputStream data(String kind, int size) { return new ByteArrayInputStream(make(kind, size)); }
    public static byte[] parse(String text) {
        byte[] data = new byte[text.length() / 2];
        for (int i = 0; i < data.length; i++) data[i] = (byte)Integer.parseInt(text.substring(i * 2, i * 2 + 2), 16);
        return data;
    }
    public InputStream hex(String text) { return new ByteArrayInputStream(parse(text)); }
    public ByteArrayOutputStream sink() { return new ByteArrayOutputStream() { public void flush() { log += "flush;"; } }; }
    public InputStream again(ByteArrayOutputStream sink) { return new ByteArrayInputStream(sink.toByteArray()); }
    public InputStream cut(ByteArrayOutputStream sink, int size) { return new ByteArrayInputStream(sink.toByteArray(), 0, size); }
    public InputStream broken() { return new InputStream() { public int read() throws IOException { throw new IOException("gone"); } }; }
    public String sent(ByteArrayOutputStream sink) { StringBuilder text = new StringBuilder(); for (byte value : sink.toByteArray()) text.append(String.format("%02x", value)); return text + ":"; }
    public String digest(ByteArrayOutputStream sink) { long sum = 0; byte[] data = sink.toByteArray(); for (byte value : data) sum = (sum * 257 + (value & 255) + 1) % 1000000007; return data.length + ":" + sum + ";"; }
    public Encoder encoder() { return new Encoder(); }
    public Decoder decoder() { return new Decoder(); }
    public static boolean packs() { Object wide = new Encoder(); return wide instanceof Encoder; }
    public static boolean unpacks() { Object wide = new Decoder(); return wide instanceof Decoder; }
    public static int constant(int which) { return new int[] {Encoder.EMatchFinderTypeBT2, Encoder.EMatchFinderTypeBT4, Encoder.kNumLenSpecSymbols, Encoder.kPropSize}[which]; }
    public ICodeProgress progress() { return (inSize, outSize) -> log += inSize + "/" + outSize + ";"; }
    public String block(Encoder encoder) throws IOException {
        long[] in = {5}, out = {5}; boolean[] done = {false};
        encoder.CodeOneBlock(in, out, done);
        return in[0] + "," + out[0] + done[0];
    }
    public String unpack(ByteArrayOutputStream packed, long size) throws IOException {
        InputStream in = again(packed); byte[] head = new byte[5]; in.read(head, 0, 5);
        Decoder decoder = new Decoder(); boolean known = decoder.SetDecoderProperties(head); ByteArrayOutputStream out = sink();
        return known + "" + decoder.Code(in, out, size) + digest(out) + in.available();
    }
    public com.badlogic.gdx.utils.compression.rangecoder.Decoder reader(ByteArrayOutputStream sink) throws IOException {
        var decoder = new com.badlogic.gdx.utils.compression.rangecoder.Decoder();
        decoder.SetStream(again(sink)); decoder.Init(); return decoder;
    }
    public static String list(byte[] data) { String text = data.length + ":"; for (byte value : data) text += value + ","; return text; }
    public static String window(InWindow w) { return w._pos + "," + w._streamPos + "," + w._bufferOffset + "," + w.GetNumAvailableBytes(); }
    public static String pairs(int[] data, int count) { String text = count + "["; for (int i = 0; i < count; i++) text += data[i] + ","; return text + "]"; }
    public static String models(short[] data) { long sum = 0; for (short value : data) sum = (sum * 4099 + value) % 1000000007; return data[0] + "," + data[data.length - 1] + "," + sum; }
}
'''

TS = r'''
export class LzmaProbe {
    log = "";
    static kind(e:any):string { return "!"+e.name+(e.name==="RuntimeException" ? ":"+e.message : ""); }
    static octet(value:number):number { value&=255; return value>127 ? value-256 : value; }
    static zeros(count:number):number[] { const data:number[]=[]; while(data.length<count) data.push(0); return data; }
    static make(kind:string,size:number):number[] {
        const data:number[]=[], words="the quick brown fox jumps over the lazy dog; ";
        let seed=7;
        for(let i=0;i<size;i++) {
            seed=(seed*1103+12345)%65536;
            let value=0;
            const part=Math.trunc(i/500)%3;
            if(kind==="steps") value=Math.trunc(i*i/5)%11;
            if(kind==="noise") value=Math.trunc(seed/7)%256;
            if(kind==="words") value=seed%13===0 ? Math.trunc(seed/256) : words.charCodeAt((i+Math.trunc(i/97)*5)%words.length);
            if(kind==="mixed") value=part===0 ? Math.trunc(seed/9)%256 : part===1 ? i%37 : 200+seed%3;
            data.push(LzmaProbe.octet(value));
        }
        return data;
    }
    source(data:number[]):any {
        let at=0;
        return {available(){ return data.length-at; }, read(into?:any,offset=0,length=0){
            if(into===undefined) return at<data.length ? data[at++]&255 : -1;
            if(length===0) return 0;
            if(at===data.length) return -1;
            let count=0;
            while(count<length && at<data.length) into[offset+count++]=data[at++];
            return count;
        }};
    }
    data(kind:string,size:number):any { return this.source(LzmaProbe.make(kind,size)); }
    static parse(text:string):number[] { const data:number[]=[]; for(let i=0;i<text.length;i+=2) data.push(LzmaProbe.octet(parseInt(text.slice(i,i+2),16))); return data; }
    hex(text:string):any { return this.source(LzmaProbe.parse(text)); }
    sink():any {
        const held:number[]=[], probe=this;
        return {held, flush(){ probe.log+="flush;"; }, write(data:any,offset=0,count=0){
            if(typeof data==="number") { held.push(LzmaProbe.octet(data)); return; }
            for(let i=0;i<count;i++) held.push(data[offset+i]);
        }};
    }
    again(sink:any):any { return this.source(sink.held); }
    cut(sink:any,size:number):any { return this.source(sink.held.slice(0,size)); }
    broken():any { return {read(){ const e=new Error("gone"); e.name="IOException"; throw e; }}; }
    sent(sink:any):string { let text=""; for(const value of sink.held) { const byte=(value&255).toString(16); text+=byte.length<2 ? "0"+byte : byte; } return text+":"; }
    digest(sink:any):string { let sum=0; for(const value of sink.held) sum=(sum*257+(value&255)+1)%1000000007; return sink.held.length+":"+sum+";"; }
    encoder():any { return new Encoder(); }
    decoder():any { return new Decoder(); }
    static packs():boolean { return ClassReflection.isInstance(Encoder,new Encoder()); }
    static unpacks():boolean { return ClassReflection.isInstance(Decoder,new Decoder()); }
    static constant(which:number):number { return [Encoder.EMatchFinderTypeBT2,Encoder.EMatchFinderTypeBT4,Encoder.kNumLenSpecSymbols,Encoder.kPropSize][which]; }
    progress():any { const probe=this; return {SetProgress(inSize:number,outSize:number){ probe.log+=inSize+"/"+outSize+";"; }}; }
    block(encoder:any):string { const inSize=[5], outSize=[5], done=[false]; encoder.CodeOneBlock(inSize,outSize,done); return inSize[0]+","+outSize[0]+done[0]; }
    unpack(packed:any,size:number):string {
        const input=this.again(packed), head=[0,0,0,0,0];
        input.read(head,0,5);
        const decoder=new Decoder(), known=decoder.SetDecoderProperties(head), out=this.sink(), done=decoder.Code(input,out,size);
        return ""+known+done+this.digest(out)+input.available();
    }
    reader(sink:any):any { const decoder=new RangeDecoder(); decoder.SetStream(this.again(sink)); decoder.Init(); return decoder; }
    static list(data:any):string { let text=data.length+":"; for(let i=0;i<data.length;i++) text+=data[i]+","; return text; }
    static window(w:any):string { return w._pos+","+w._streamPos+","+w._bufferOffset+","+w.GetNumAvailableBytes(); }
    static pairs(data:any,count:number):string { let text=count+"["; for(let i=0;i<count;i++) text+=data[i]+","; return text+"]"; }
    static models(data:any):string { let sum=0; for(let i=0;i<data.length;i++) sum=(sum*4099+data[i])%1000000007; return data[0]+","+data[data.length-1]+","+sum; }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/LzmaProbe.java').write_text(JAVA)
    module = f'{ROOT}/modules/gdx/'
    (directory/'lzmaprobe.ts').write_text(f'import {{Encoder, Decoder}} from "{module}compression.c";\nimport {{Decoder as RangeDecoder}} from "{module}rangecoder.c";\nimport {{ClassReflection}} from "{module}contracts.c";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.LzmaProbe lzmaprobe.ts\n')
    # The two pairs of classes called Encoder and Decoder: the fixture holds those of "lzma".
    names = {'compression.c': (LZMA, WINDOW, TREE, OUTPUT), 'rangecoder.c': (RANGE_OUT, RANGE_IN, BITS_OUT, BITS_IN)}
    java = 'import probes.LzmaProbe;\n' + ''.join(f'import {owner};\n' for group in names.values() for owner in group)
    return java, 'import {LzmaProbe} from "./lzmaprobe.ts";\n' + ''.join(f'import {{{", ".join(map(simple, group))}}} from "{module}{file}";\n' for file, group in names.items())
