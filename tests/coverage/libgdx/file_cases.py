"""FileHandle, Files and FileHandleStream on real files in a temporary directory."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
FILES, HANDLE, STREAM = 'com.badlogic.gdx.Files', 'com.badlogic.gdx.files.FileHandle', 'com.badlogic.gdx.files.FileHandleStream'
KIND = FILES + '$FileType'
S = 'java.lang.String'
FILTER, NAMES = 'java.io.FileFilter', 'java.io.FilenameFilter'
UTIL = 'com.badlogic.gdx.utils.'

PATHS = [
    '', '/', '//', '.', '..', 'a', 'a/', '/a', '/a/', 'a.txt', 'a.tar.gz', '.hidden', 'a.', '..x', 'dir/a.txt', '/dir/a.txt', '//dir///a.txt//',
    'dir.d/a', 'dir.d/.x', './a.txt', 'dir/../a.txt', 'a b/c d.e f', 'é/😀.png', 'a\\b.txt', 'c:\\x\\y.z', ' ', 'a:b',
]
TYPES = ['Classpath', 'Internal', 'External', 'Absolute', 'Local']
# A room holds a.txt, b.bin, bom.txt, empty, dir/c.txt, dir/e.xml and dir/deep/d.txt.
TEXTS = ['', 'plain', 'é😀\n', 'a\r\nb\rc\n\nd', '\ud800', 'tab\t\u0000end', '\u20ac']
CHARSETS = ['UTF-8', 'ISO-8859-1', 'US-ASCII', 'UTF-16', 'UTF-16BE', 'UTF-16LE', 'utf-8', 'nope']


def lit(text):
    return json.dumps(text)


def room(body):
    """Bodies name the probe t. Every handle comes from its own new directory."""
    return 'var t=new FileProbe(); try { ' + body + ' } catch(Exception e) { return t.kind(e); } finally { t.done(); }'


def path_cases():
    for text in PATHS:
        for method in ('path()', 'name()', 'extension()', 'nameWithoutExtension()', 'pathWithoutExtension()', 'toString()', 'hashCode()', 'type()'):
            # A JVM enum hash changes between runs, so hashes compare as differences.
            answer = {'type()': '.ordinal()', 'hashCode()': '-new FileHandle("base").hashCode()|0'}.get(method, '')
            yield HANDLE, method, f'return new FileHandle({lit(text)}).{method}{answer};'
        yield HANDLE, 'parent()', f'return new FileHandle({lit(text)}).parent().path()+"|"+new FileHandle({lit(text)}).parent().parent().path();'
        yield HANDLE, 'file()', f'return new FileHandle({lit(text)}).file().getPath();'
        for name in ('x.txt', '/x', 'x/y/', '', '..'):
            yield HANDLE, f'child({S})', f'return new FileHandle({lit(text)}).child({lit(name)}).path();'
            yield HANDLE, f'sibling({S})', room(f'return new FileHandle({lit(text)}).sibling({lit(name)}).path();')
        for kind in TYPES:
            start = f'var f=new FileProbe().files().getFileHandle({lit(text)},FileType.{kind}); '
            yield FILES, f'getFileHandle({S},{KIND})', start + 'return f.path()+f.type().ordinal();'
            yield HANDLE, 'parent()', start + 'return f.parent().path()+f.parent().type().ordinal();'
            yield HANDLE, f'child({S})', start + 'var c=f.child("k"); return c.path()+c.type().ordinal();'
            yield HANDLE, 'file()', start + 'return new FileProbe().roots(f.file().getPath());'
            yield FILES, f'{kind.lower()}({S})', f'var f=new FileProbe().files().{kind.lower()}({lit(text)}); return f.path()+f.type().ordinal();'
    yield HANDLE, 'hashCode()', 'var f=new FileProbe().files(); return f.internal("a").hashCode()==f.local("a").hashCode();'
    for one, two in (('a', 'a'), ('a', 'b'), ('a/', 'a'), ('a\\b', 'a/b'), ('/a', 'a')):
        yield HANDLE, 'equals(java.lang.Object)', f'return new FileHandle({lit(one)}).equals(new FileHandle({lit(two)}));'
    for other in ('null', '"a"', 'new FileProbe().files().internal("a")', 'new FileProbe().files().absolute("a")'):
        yield HANDLE, 'equals(java.lang.Object)', f'return new FileHandle("a").equals({other});'
    yield HANDLE, '<init>(java.io.File)', 'return new FileHandle(FileProbe.file("a//b/")).path();'
    yield HANDLE, f'<init>({S})', 'return new FileHandle("a//b/").path();'
    for method in ('getExternalStoragePath()', 'getLocalStoragePath()'):
        yield FILES, method, f'var p=new FileProbe().files().{method}; return p.startsWith("/")+","+p.endsWith("/")+new FileHandle(p).isDirectory();'
    for method in ('isExternalStorageAvailable()', 'isLocalStorageAvailable()'):
        yield FILES, method, f'return new FileProbe().files().{method};'
    yield 'com.badlogic.gdx.Gdx', 'files', 'return Gdx.files.internal("x/y").path()+Gdx.files.local("z").type().ordinal();'


def read_cases():
    names = ['a.txt', 'b.bin', 'bom.txt', 'empty', 'dir', 'none', 'dir/none/x']
    for name in names:
        f = f'var f=t.at({lit(name)}); '
        yield HANDLE, 'read()', room(f + 'return FileProbe.drain(f.read());')
        yield HANDLE, 'read(int)', room(f + 'return FileProbe.drain(f.read(3));')
        yield HANDLE, 'readBytes()', room(f + 'return FileProbe.list(f.readBytes());')
        yield HANDLE, 'readString()', room(f + 'return FileProbe.units(f.readString());')
        yield HANDLE, 'reader()', room(f + 'return FileProbe.text(f.reader());')
        yield HANDLE, 'reader(int)', room(f + 'return FileProbe.lines(f.reader(16));')
        for charset in CHARSETS:
            yield HANDLE, f'readString({S})', room(f + f'return FileProbe.units(f.readString("{charset}"));')
            yield HANDLE, f'reader({S})', room(f + f'return FileProbe.text(f.reader("{charset}"));')
            yield HANDLE, f'reader(int,{S})', room(f + f'return FileProbe.lines(f.reader(16,"{charset}"));')
        for method in ('length()', 'exists()', 'isDirectory()'):
            answer = 'FileProbe.directoryLength(f)' if name == 'dir' and method == 'length()' else f'f.{method}'
            yield HANDLE, method, room(f + f'return {answer};')
        yield HANDLE, 'lastModified()', room(f + 'return FileProbe.recent(f.lastModified());')
        for offset, size in ((0, 6), (2, 4), (0, 0), (5, 3), (-1, 2), (6, 0)):
            yield HANDLE, 'readBytes(byte[],int,int)', room(f + f'var b=new byte[6]; var n=f.readBytes(b,{offset},{size}); return n+FileProbe.list(b);')
        for kind in TYPES:
            typed = f'var f=t.of({lit(name)},FileType.{kind}); '
            yield HANDLE, 'readString()', room(typed + 'return FileProbe.units(f.readString());')
            for method in ('length()', 'exists()', 'isDirectory()'):
                answer = 'FileProbe.directoryLength(f)' if name == 'dir' and kind != 'Classpath' and method == 'length()' else f'f.{method}'
                yield HANDLE, method, room(typed + f'return {answer};')
    for size in (0, -1):
        for call, method in ((f'read({size})', 'read(int)'), (f'reader({size})', 'reader(int)'), (f'reader({size},"UTF-8")', f'reader(int,{S})')):
            yield HANDLE, method, room(f'return t.at("a.txt").{call}==null;')
    yield HANDLE, 'read(int)', room('var i=t.at("a.txt").read(8); var a=i.read(); i.mark(4); var b=i.read(); i.reset(); var c=i.read(); return a+","+b+","+c+","+i.markSupported()+i.available();')
    yield HANDLE, 'read()', room('var i=t.at("b.bin").read(); var b=new byte[4]; var n=i.read(b,1,2); var s=i.skip(3); return n+FileProbe.list(b)+s+","+i.read()+","+i.available()+i.markSupported();')
    yield HANDLE, 'read()', room('var i=t.at("b.bin").read(); i.close(); return i.read();')
    yield HANDLE, 'read()', room('var i=t.at("b.bin").read(); return i.read(new byte[2],1,2);')
    yield HANDLE, 'reader(int)', room('var r=t.at("a.txt").reader(8); var a=r.readLine(); r.mark(4); var b=r.read(); r.reset(); return a+b+r.readLine()+r.ready()+r.readLine()+r.readLine();')


def write_cases():
    for text in TEXTS:
        for append in ('true', 'false'):
            for name in ('a.txt', 'new.txt', 'x/y/new.txt'):
                f = f'var f=t.at({lit(name)}); '
                yield HANDLE, f'writeString({S},boolean)', room(f + f'f.writeString({lit(text)},{append}); return FileProbe.list(f.readBytes());')
            for charset in CHARSETS:
                yield HANDLE, f'writeString({S},boolean,{S})', room(f'var f=t.at("a.txt"); f.writeString({lit(text)},{append},"{charset}"); return FileProbe.list(f.readBytes());')
                yield HANDLE, f'writer(boolean,{S})', room(f'var f=t.at("a.txt"); var w=f.writer({append},"{charset}"); w.write({lit(text)}); w.write(65); w.flush(); w.append({lit(text)}); w.close(); return FileProbe.list(f.readBytes());')
            yield HANDLE, 'writer(boolean)', room(f'var f=t.at("a.txt"); var w=f.writer({append}); w.write({lit(text)}); w.close(); w.close(); return FileProbe.list(f.readBytes());')
    data = 'var b=new byte[]{1,-2,127,-128,0}; '
    for append in ('true', 'false'):
        for name in ('b.bin', 'n/n', 'dir'):
            f = f'var f=t.at({lit(name)}); ' + data
            yield HANDLE, 'writeBytes(byte[],boolean)', room(f + f'f.writeBytes(b,{append}); return FileProbe.list(f.readBytes());')
            for part in ('1,3', '0,0', '5,0', '3,3', '-1,2'):
                yield HANDLE, 'writeBytes(byte[],int,int,boolean)', room(f + f'f.writeBytes(b,{part},{append}); return FileProbe.list(f.readBytes());')
            yield HANDLE, 'write(boolean)', room(f + f'var o=f.write({append}); o.write(b); o.write(300); o.write(b,1,2); o.flush(); o.close(); o.close(); return FileProbe.list(f.readBytes());')
            for size in (4, 0):
                yield HANDLE, 'write(boolean,int)', room(f + f'var o=f.write({append},{size}); o.write(b); o.close(); return FileProbe.list(f.readBytes());')
            for source in ('t.at("a.txt").read()', 't.at("a.txt").read(4)', 't.broken()'):
                yield HANDLE, 'write(java.io.InputStream,boolean)', room(f + f'f.write({source},{append}); return FileProbe.list(f.readBytes());')
        yield HANDLE, 'write(java.io.InputStream,boolean)', room(f'try {{ t.at("q").write(t.broken(),{append}); }} catch(Exception e) {{ }} return t.log+t.at("q").length();')
    yield HANDLE, 'write(boolean)', room('var o=t.at("b.bin").write(false); o.close(); o.write(1); return "open";')
    yield HANDLE, 'writer(boolean)', room('var w=t.at("b.bin").writer(false); w.close(); w.write("x"); return "open";')
    for kind in TYPES:
        f = f'var f=t.of("new/n.txt",FileType.{kind}); '
        yield HANDLE, 'write(boolean)', room(f + 'var o=f.write(false); o.write(7); o.close(); return t.tree();')
        yield HANDLE, 'writer(boolean)', room(f + 'var w=f.writer(false); w.write("w"); w.close(); return t.tree();')
        yield HANDLE, f'writeString({S},boolean)', room(f + 'f.writeString("w",false); return t.tree();')
        yield HANDLE, 'writeBytes(byte[],boolean)', room(f + 'f.writeBytes(new byte[]{66},false); return t.tree();')


def tree_cases():
    for name in ('.', 'dir', 'dir/deep', 'a.txt', 'none'):
        f = f'var f=t.at({lit(name)}); '
        yield HANDLE, 'list()', room(f + 'return t.names(f.list());')
        for suffix in ('.txt', '.xml', '', 'e', '.none'):
            yield HANDLE, f'list({S})', room(f + f'return t.names(f.list({lit(suffix)}));')
        for text in ('', 'a', '.txt'):
            yield HANDLE, f'list({FILTER})', room(f + f'return t.names(f.list(t.byFile({lit(text)})));')
            yield HANDLE, f'list({NAMES})', room(f + f'return t.names(f.list(t.byName({lit(text)})));')
        yield HANDLE, f'list({FILTER})', room(f + 't.names(f.list(t.byFile(""))); return t.sorted();')
        yield HANDLE, f'list({NAMES})', room(f + 't.names(f.list(t.byName(""))); return t.sorted();')
        for method in ('delete()', 'deleteDirectory()'):
            yield HANDLE, method, room(f + f'return f.{method}+t.tree();')
        yield HANDLE, 'mkdirs()', room(f + 'f.mkdirs(); return t.tree();')
        yield HANDLE, 'emptyDirectory()', room(f + 'f.emptyDirectory(); return t.tree();')
        for keep in ('true', 'false'):
            yield HANDLE, 'emptyDirectory(boolean)', room(f + f'f.emptyDirectory({keep}); return t.tree();')
        for kind in TYPES:
            typed = f'var f=t.of({lit(name)},FileType.{kind}); '
            yield HANDLE, 'list()', room(typed + 'return t.names(f.list());')
            for call in ('delete()', 'deleteDirectory()', 'emptyDirectory()', 'mkdirs()'):
                yield HANDLE, call, room(typed + f'f.{call}; return t.tree();')
        for target in ('dir', 'a.txt', 'new', 'x/y', 'dir/deep/z'):
            if target.startswith(name + '/') or name == '.' or target == name:
                continue
            # Upstream empties a file copied onto itself. ZX keeps its contents.
            for call in ('moveTo',) if (name, target) == ('dir/deep', 'dir') else ('copyTo', 'moveTo'):
                yield HANDLE, f'{call}({HANDLE})', room(f + f'f.{call}(t.at({lit(target)})); return t.tree();')
    yield HANDLE, 'mkdirs()', room('t.at("p/q/r").mkdirs(); return t.tree();')
    yield HANDLE, 'mkdirs()', room('t.at("a.txt/r").mkdirs(); return t.tree();')
    for kind in TYPES:
        for call in ('copyTo', 'moveTo'):
            yield HANDLE, f'{call}({HANDLE})', room(f't.of("a.txt",FileType.{kind}).{call}(t.at("new")); return t.tree();')
            yield HANDLE, f'{call}({HANDLE})', room(f't.at("a.txt").{call}(t.of("new",FileType.{kind})); return t.tree();')
            yield HANDLE, f'{call}({HANDLE})', room(f't.of("dir",FileType.{kind}).{call}(t.at("new")); return t.tree();')
    for method, answer in (('tempFile', 'f.length()+","+f.isDirectory()'), ('tempDirectory', 'f.list().length+","+f.isDirectory()')):
        for prefix in ('abc', 'gdx.probe', 'ab', ''):
            yield HANDLE, f'{method}({S})', room(f'var f=FileHandle.{method}({lit(prefix)}); var a={answer}+f.name().startsWith("{prefix}")+f.name().endsWith(".tmp")+f.type().ordinal()+f.parent().path(); f.delete(); return a+f.exists();')


def stream_cases():
    calls = {
        f'child({S})': 'child("a")', f'sibling({S})': 'sibling("a")', 'parent()': 'parent()', 'read()': 'read()', 'write(boolean)': 'write(false)',
        'list()': 'list()', 'mkdirs()': 'mkdirs()', 'delete()': 'delete()', 'deleteDirectory()': 'deleteDirectory()', 'emptyDirectory()': 'emptyDirectory()',
        'emptyDirectory(boolean)': 'emptyDirectory(true)', f'copyTo({HANDLE})': 'copyTo(t.at("new"))', f'moveTo({HANDLE})': 'moveTo(t.at("new"))',
    }
    for method, call in calls.items():
        yield STREAM, method, room(f'var s=t.plain("p/q.r"); s.{call}; return "accepted";')
    for method in ('isDirectory()', 'exists()', 'length()'):
        yield STREAM, method, room(f'return t.plain("p/q.r").{method};')
    yield STREAM, f'<init>({S})', room('var s=t.plain("p//q.r"); return s.path()+s.name()+s.type().ordinal()+s.extension();')
    yield STREAM, 'read()', room('var s=t.stream("p/q.r"); return FileProbe.units(s.readString())+FileProbe.list(s.readBytes())+FileProbe.lines(s.reader(8))+t.log;')
    yield STREAM, 'write(boolean)', room('var s=t.stream("p/q.r"); t.at("a.txt").copyTo(s); s.writeBytes(new byte[]{1,2,3},1,2,true); return t.log;')
    yield STREAM, 'write(boolean)', room('t.at("a.txt").copyTo(t.plain("p")); return "copied";')


def json_file_cases():
    for text in ('{a:1,b:[2,"é"]}', '[1', '', '5'):
        start = f'var f=t.at("j.json"); f.writeString({lit(text)},false); '
        yield UTIL + 'JsonReader', f'parse({HANDLE})', room(start + 'var v=new JsonReader().parse(f); return v==null ? "null" : v.toJson(OutputType.json);')
        yield UTIL + 'JsonMatcher', f'parseValue({HANDLE})', room(start + 'return new JsonMatcher("(a)").parseValue(f).toJson(OutputType.json);')
        yield UTIL + 'JsonSkimmer', f'parse({HANDLE})', room(start + 'var s=new JsonSkimmer(); s.parse(f); return s.isStopped();')
    for name in ('none', 'dir'):
        yield UTIL + 'JsonReader', f'parse({HANDLE})', room(f'return new JsonReader().parse(t.at("{name}"))==null;')
        yield UTIL + 'JsonSkimmer', f'parse({HANDLE})', room(f'new JsonSkimmer().parse(t.at("{name}")); return "read";')
        yield UTIL + 'JsonMatcher', f'parseValue({HANDLE})', room(f'return new JsonMatcher("(a)").parseValue(t.at("{name}"))==null;')


def fixtures():
    yield from path_cases()
    yield from read_cases()
    yield from write_cases()
    yield from tree_cases()
    yield from stream_cases()
    yield from json_file_cases()


CHECKS = {FILES: 'new FileProbe().files()', HANDLE: 'new FileProbe().plain("a")', STREAM: 'new FileProbe().plain("a")'}


def simple(owner):
    return owner.split('.')[-1]


def type_checks():
    for owner in CHECKS:
        yield owner, '@type', f'file{simple(owner)}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'fileCase{i}()'


def ts(body):
    # Only code outside string literals changes.
    parts = re.split(r'("(?:[^"\\]|\\.)*")', body)
    for i in range(0, len(parts), 2):
        part = parts[i].replace('catch(Exception e)', 'catch(e:any)')
        part = re.sub(r'new byte\[\]\{([^}]*)\}', r'[\1]', part)
        part = re.sub(r'new byte\[(\d+)\]', lambda m: '[' + ','.join(['0'] * int(m[1])) + ']', part)
        parts[i] = re.sub(r'\bvar (\w+)=', r'let \1:any=', part)
    return ''.join(parts)


def helpers(language):
    java = language == 'java'
    for owner, value in CHECKS.items():
        name = simple(owner)
        if java:
            yield f'static Object file{name}Type() {{ Object wide={value}; Object other=new Rectangle(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function file{name}Type() {{ const wide:unknown={value}; return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},new Rectangle()); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if java:
            yield f'static Object fileCase{i}() {{ {body} }}\n'
        else:
            yield f'function fileCase{i}():any {{ {ts(body)} }}\n'


JAVA = r'''package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.files.*;
import com.badlogic.gdx.utils.GdxRuntimeException;
import java.io.*;
import java.util.*;
public class FileProbe {
    public String log = "";
    private final ArrayList<String> seen = new ArrayList<>();
    private FileHandle root;
    public Files files() { return Gdx.files; }
    public static File file(String path) { return new File(path); }
    private FileHandle root() {
        if (root == null) {
            root = FileHandle.tempDirectory("gdxprobe");
            root.child("a.txt").writeString("one\ntwo\r\nthr\u00e9e", false);
            root.child("b.bin").writeBytes(new byte[] {0, 1, -1, -128, 127, 13, 10, -61, -87, 65}, false);
            root.child("bom.txt").writeBytes(new byte[] {-1, -2, 65, 0, -84, 32, 66}, false);
            root.child("empty").writeString("", false);
            root.child("dir/c.txt").writeString("c", false);
            root.child("dir/e.xml").writeString("<e/>", false);
            root.child("dir/deep/d.txt").writeString("d", false);
        }
        return root;
    }
    public void done() { if (root != null) root.deleteDirectory(); }
    public FileHandle at(String name) { return name.equals(".") ? root() : root().child(name); }
    private static String up(String base) {
        String text = "..";
        for (int i = 1, n = base.split("/").length - 1; i < n; i++) text += "/..";
        return text;
    }
    public FileHandle of(String name, Files.FileType type) {
        String path = at(name).path();
        if (type == Files.FileType.External) path = up(Gdx.files.getExternalStoragePath()) + path;
        if (type == Files.FileType.Local) path = up(Gdx.files.getLocalStoragePath()) + path;
        return Gdx.files.getFileHandle(path, type);
    }
    // Directory sizes depend on the filesystem. Check against its own metadata.
    static long size(File file) {
        try { return java.nio.file.Files.size(file.toPath()); }
        catch (IOException e) { throw new UncheckedIOException(e); }
    }
    public static long directoryLength(FileHandle f) { return f.length() - size(f.file()); }
    public String clean(String text) {
        if (text == null) return "null";
        if (root != null) text = text.replace(root.path(), "D");
        String home = up(Gdx.files.getExternalStoragePath()), here = up(Gdx.files.getLocalStoragePath());
        boolean localFirst = here.length() > home.length();
        return text.replace((localFirst ? here : home) + "D", "D").replace((localFirst ? home : here) + "D", "D").replace("\n", "|");
    }
    public String roots(String path) {
        String home = Gdx.files.getExternalStoragePath(), here = Gdx.files.getLocalStoragePath();
        return (path + "/").replace(here, "HERE/").replace(home, "HOME/");
    }
    public String kind(Exception e) {
        String name = e.getClass().getSimpleName();
        boolean told = e instanceof RuntimeException && !(e instanceof IndexOutOfBoundsException) && !(e instanceof NullPointerException);
        return name + (told ? ":" + clean(e.getMessage()) : "");
    }
    public static String list(byte[] data) {
        String text = data.length + ":";
        for (byte value : data) text += value + ",";
        return text;
    }
    public static String units(String data) {
        String text = data.length() + ":";
        for (int i = 0; i < data.length(); i++) text += (int)data.charAt(i) + ",";
        return text;
    }
    public static String drain(InputStream input) throws IOException {
        String text = "";
        for (int value; (value = input.read()) != -1;) text += value + ",";
        input.close();
        return text;
    }
    public static String text(Reader input) throws IOException {
        String text = "";
        for (int value; (value = input.read()) != -1;) text += value + ",";
        input.close();
        return text;
    }
    public static String lines(BufferedReader input) throws IOException {
        String text = "";
        for (String line; (line = input.readLine()) != null;) text += units(line) + ";";
        input.close();
        return text;
    }
    public static boolean recent(long time) { return Math.abs(System.currentTimeMillis() - time) < 600000; }
    public String names(FileHandle[] handles) {
        ArrayList<String> names = new ArrayList<>();
        for (FileHandle handle : handles) names.add(clean(handle.path()) + handle.type().ordinal());
        Collections.sort(names);
        return String.join(";", names);
    }
    private void walk(FileHandle handle, ArrayList<String> out) {
        for (FileHandle child : handle.list()) {
            if (child.isDirectory()) { out.add(clean(child.path()) + "/"); walk(child, out); }
            else out.add(clean(child.path()) + "=" + child.length());
        }
    }
    public String tree() {
        ArrayList<String> out = new ArrayList<>();
        walk(root(), out);
        Collections.sort(out);
        return String.join(";", out);
    }
    public String sorted() { Collections.sort(seen); return String.join(";", seen); }
    public FileFilter byFile(String part) {
        return new FileFilter() { public boolean accept(File file) {
            seen.add(clean(file.getPath()) + file.isDirectory() + (file.isDirectory() ? file.length() - size(file) : file.length()) + file.getName() + clean(file.getParent()));
            return file.getName().contains(part);
        } };
    }
    public FilenameFilter byName(String part) {
        return new FilenameFilter() { public boolean accept(File directory, String name) {
            seen.add(clean(directory.getPath()) + directory.isDirectory() + name);
            return name.contains(part);
        } };
    }
    public InputStream broken() {
        return new InputStream() {
            private int left = 3;
            public int read() throws IOException { if (left-- > 0) return 88; throw new IOException("gone"); }
            public int read(byte[] data, int offset, int length) throws IOException { throw new IOException("gone"); }
            public void close() { log += "close;"; }
        };
    }
    public FileHandle plain(String path) { return new FileHandleStream(path) {}; }
    public FileHandle stream(String path) {
        return new FileHandleStream(path) {
            public InputStream read() { log += "read;"; return new ByteArrayInputStream(new byte[] {104, 105, 10, 33}); }
            public OutputStream write(boolean append) {
                log += "write " + append + ";";
                return new ByteArrayOutputStream() { public void close() { log += FileProbe.list(toByteArray()); } };
            }
        };
    }
}
'''

TS = r'''
import {statSync} from "ziran/process/fs";
export class FileProbe {
    static directoryLength(f:any):number { return f.length()-statSync(f.file().getPath()).size; }
    log = "";
    seen:string[] = [];
    base:any = null;
    files():any { return new Files(); }
    static file(path:string):any { return {getPath:()=>"a/b"}; }
    root():any {
        if(this.base===null) {
            this.base=FileHandle.tempDirectory("gdxprobe");
            const root=this.base;
            root.child("a.txt").writeString("one\ntwo\r\nthr\u00e9e",false);
            root.child("b.bin").writeBytes([0,1,-1,-128,127,13,10,-61,-87,65],false);
            root.child("bom.txt").writeBytes([-1,-2,65,0,-84,32,66],false);
            root.child("empty").writeString("",false);
            root.child("dir/c.txt").writeString("c",false);
            root.child("dir/e.xml").writeString("<e/>",false);
            root.child("dir/deep/d.txt").writeString("d",false);
        }
        return this.base;
    }
    done():void { if(this.base!==null) this.base.deleteDirectory(); }
    at(name:string):any { return name==="." ? this.root() : this.root().child(name); }
    static up(base:string):string { let text=".."; for(let i=1,n=base.split("/").length-2;i<n;i++) text+="/.."; return text; }
    of(name:string,type:any):any {
        let path=this.at(name).path();
        const files=new Files();
        if(type.name()==="External") path=FileProbe.up(files.getExternalStoragePath())+path;
        if(type.name()==="Local") path=FileProbe.up(files.getLocalStoragePath())+path;
        return files.getFileHandle(path,type);
    }
    clean(text:any):string {
        if(text===null || text===undefined) return "null";
        if(this.base!==null) text=text.split(this.base.path()).join("D");
        const files=new Files();
        const home=FileProbe.up(files.getExternalStoragePath()), here=FileProbe.up(files.getLocalStoragePath());
        const localFirst=here.length>home.length;
        return text.split((localFirst ? here : home)+"D").join("D").split((localFirst ? home : here)+"D").join("D").split("\n").join("|");
    }
    roots(path:string):string {
        const files=new Files();
        return (path+"/").split(files.getLocalStoragePath()).join("HERE/").split(files.getExternalStoragePath()).join("HOME/");
    }
    kind(e:any):string {
        const told=["IOException","IndexOutOfBoundsException","NullPointerException"].indexOf(e.name)<0;
        return e.name+(told ? ":"+this.clean(e.message) : "");
    }
    static list(data:any):string { let text=data.length+":"; for(let i=0;i<data.length;i++) text+=data[i]+","; return text; }
    static units(data:string):string { let text=data.length+":"; for(let i=0;i<data.length;i++) text+=data.charCodeAt(i)+","; return text; }
    static drain(input:any):string { let text=""; for(let value=input.read();value!==-1;value=input.read()) text+=value+","; input.close(); return text; }
    static text(input:any):string { return FileProbe.drain(input); }
    static lines(input:any):string { let text=""; for(let line=input.readLine();line!==null;line=input.readLine()) text+=FileProbe.units(line)+";"; input.close(); return text; }
    static recent(time:number):boolean { return Math.abs(Date.now()-time)<600000; }
    names(handles:any[]):string { return handles.map((handle:any)=>this.clean(handle.path())+handle.type().ordinal()).sort().join(";"); }
    walk(handle:any,out:string[]):void {
        for(const child of handle.list()) {
            if(child.isDirectory()) { out.push(this.clean(child.path())+"/"); this.walk(child,out); }
            else out.push(this.clean(child.path())+"="+child.length());
        }
    }
    tree():string { const out:string[]=[]; this.walk(this.root(),out); return out.sort().join(";"); }
    sorted():string { return this.seen.sort().join(";"); }
    byFile(part:string):any {
        const probe=this;
        return {accept(file:any){
            probe.seen.push(probe.clean(file.getPath())+file.isDirectory()+(file.isDirectory() ? file.length()-statSync(file.getPath()).size : file.length())+file.getName()+probe.clean(file.getParent()));
            return file.getName().includes(part);
        }};
    }
    byName(part:string):any {
        const probe=this;
        return {accept(directory:any,name:string){
            probe.seen.push(probe.clean(directory.getPath())+directory.isDirectory()+name);
            return name.includes(part);
        }};
    }
    broken():any {
        const probe=this;
        return {read(){ const e=new Error("gone"); e.name="IOException"; throw e; }, close(){ probe.log+="close;"; }};
    }
    plain(path:string):any { return new FileHandleStream(path); }
    stream(path:string):any {
        const probe=this, s:any=new FileHandleStream(path);
        s.read=()=>{
            probe.log+="read;";
            const bytes=[104,105,10,33]; let at=0;
            return {chars:false, close(){}, read(into:number[],offset:number,length:number){
                if(at===bytes.length) return -1;
                let count=0;
                while(count<length && at<bytes.length) into[offset+count++]=bytes[at++];
                return count;
            }};
        };
        s.write=(append:boolean)=>{
            probe.log+="write "+append+";";
            const held:number[]=[];
            return {
                write(data:any,offset=0,length=-1){ const n=length<0 ? data.length : length; for(let i=0;i<n;i++) held.push(data[offset+i]); },
                flush(){}, close(){ probe.log+=FileProbe.list(held); },
            };
        };
        return s;
    }
}
'''


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/FileProbe.java').write_text(JAVA)
    files = f'{ROOT}/modules/gdx/files.c'
    (directory/'fileprobe.ts').write_text(f'import {{FileHandle, FileHandleStream, Files}} from "{files}";\n' + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.FileProbe fileprobe.ts\n')
    names = [simple(owner) for owner in CHECKS]
    java = 'import probes.FileProbe;\n' + ''.join(f'import {owner};\n' for owner in CHECKS)
    return java, f'import {{FileProbe}} from "./fileprobe.ts";\nimport {{{", ".join(names)}}} from "{files}";\n'
