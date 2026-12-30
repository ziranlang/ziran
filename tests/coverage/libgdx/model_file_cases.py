"""3D models from .g3dj, .g3db, .obj and .mtl files, on the JVM and ZX.
FileModelTrace writes down every part of the read data and of the built model."""
import json
import struct
from pathlib import Path

from loaded_cases import IMAGE
from manager_cases import BEGIN as ASSET_BEGIN, END, MANAGER, TEXT
from manager_cases import ts as convert
from pixmap_cases import FILE, safe
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.g3d.'
MODEL, PROVIDER, READER = G+'Model', G+'utils.TextureProvider', 'com.badlogic.gdx.utils.BaseJsonReader'
BASE, JSON, OBJ = 'com.badlogic.gdx.assets.loaders.ModelLoader', G+'loader.G3dModelLoader', G+'loader.ObjLoader'
PARAMS, FLIPPED = BASE+'$ModelParameters', OBJ+'$ObjLoaderParameters'
HELD, RESOLVER = PROVIDER+'$AssetTextureProvider', 'com.badlogic.gdx.assets.loaders.FileHandleResolver'
DATA = G+'model.data.ModelData'
BEGIN = ASSET_BEGIN.replace('AssetTrace', 'FileModelTrace')

SHAPE = {'version': [0, 1], 'id': 'ship', 'meshes': [
    {'id': 'hull', 'attributes': ['POSITION', 'NORMAL', 'TEXCOORD0', 'BLENDWEIGHT0'],
     'vertices': [0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 2, 0, 0, 0, 0, 1, 1, 0, 0, 0.5, 0, 3, 0.5, 0, 1, 0, 0, 1, 1, 0.25],
     'parts': [{'id': 'all', 'type': 'TRIANGLES', 'indices': [0, 1, 2]}, {'id': 'edge', 'type': 'LINE_STRIP', 'indices': [2, 1]}]},
    {'attributes': ['POSITION', 'COLORPACKED', 'TANGENT', 'BINORMAL', 'COLOR', 'TEXCOORD0', 'TEXCOORD1', 'BLENDWEIGHT0', 'BLENDWEIGHT1'], 'vertices': [0.5]*44, 'parts': [{'id': 'raw', 'type': 'POINTS', 'indices': []}]}],
    'materials': [
        {'id': 'red', 'diffuse': [1, 0, 0], 'ambient': [0.1, 0.2, 0.3], 'emissive': [0, 0, 1], 'specular': [1, 1, 1], 'reflection': [0.5, 0.5, 0.5], 'shininess': 4.5, 'opacity': 0.25},
        {'id': 'plain'},
        {'id': 'skin', 'textures': [{'id': str(i), 'filename': name, 'type': kind, **more} for i, (name, kind, more) in enumerate((
            ('a.png', 'DIFFUSE', {'uvTranslation': [0.25, 0.5], 'uvScaling': [2, 3]}), ('b.png', 'specular', {}), ('a.png', 'BUMP', {}), ('a.png', 'NORMAL', {}), ('b.png', 'AMBIENT', {}),
            ('b.png', 'EMISSIVE', {}), ('a.png', 'REFLECTION', {}), ('a.png', 'SHININESS', {}), ('a.png', 'TRANSPARENCY', {}), ('a.png', 'NONE', {}), ('a.png', 'odd', {})))]}],
    'nodes': [
        {'id': 'root', 'translation': [1, 2, 3], 'rotation': [0, 0, 0.7071, 0.7071], 'scale': [2, 2, 2], 'parts': [
            {'meshpartid': 'all', 'materialid': 'red', 'bones': [{'node': 'tip', 'translation': [1, 0, 0], 'rotation': [0, 1, 0, 0], 'scale': [2, 1, 1]}, {'node': 'root'}]},
            {'meshpartid': 'edge', 'materialid': 'skin'}], 'children': [{'id': 'tip', 'translation': [0, 1, 0]}, {'id': 'end', 'mesh': 'hull', 'children': [{'id': 'last', 'scale': [1, 2, 1]}]}]},
        {'id': 'loose', 'parts': [{'meshpartid': 'raw', 'materialid': 'plain'}]}],
    'animations': [
        {'id': 'fly', 'bones': [
            {'boneId': 'root', 'translation': [{'keytime': 0, 'value': [0, 0, 0]}, {'keytime': 1500, 'value': [1, 1, 1]}, {'keytime': 700}], 'rotation': [{'keytime': 250, 'value': [0, 0, 0, 1]}, {}], 'scaling': [{'keytime': 100, 'value': [3, 3, 3]}, {'keytime': 2}]},
            {'boneId': 'nobody', 'translation': [{'keytime': 9000, 'value': [1, 1, 1]}]}, {'boneId': 'tip'}, {'boneId': 'end', 'scaling': []}]},
        {'id': 'still', 'bones': []}, {'id': 'none'}]}
OLD = {'version': [0, 1], 'nodes': [{'id': 'n'}], 'animations': [{'id': 'walk', 'bones': [{'boneId': 'n', 'keyframes': [
    {'keytime': 100, 'translation': [1, 2, 3]}, {'keytime': 2000, 'rotation': [0, 0, 1, 0], 'scale': [2, 2, 2]}, {'translation': [1, 2]}, {'keytime': 300, 'translation': [4, 5, 6], 'scale': [1, 1]}]}]}]}


def packed(value):
    """Universal Binary JSON."""
    if isinstance(value, dict):
        return b'{'+b''.join(b'i'+bytes([len(k)])+k.encode()+packed(v) for k, v in value.items())+b'}'
    if isinstance(value, list):
        return b'['+b''.join(map(packed, value))+b']'
    if isinstance(value, str):
        return b'Si'+bytes([len(value)])+value.encode()
    if isinstance(value, int):
        return b'l'+struct.pack('>i', value)
    return b'd'+struct.pack('>f', value)


def quoted(text):
    return json.dumps(text)


def changed(*path, to=None):
    """SHAPE with one place replaced, or removed."""
    out = json.loads(json.dumps(SHAPE))
    at = out
    for step in path[:-1]:
        at = at[step]
    if to is None:
        del at[path[-1]]
    else:
        at[path[-1]] = to
    return out


BROKEN = [changed('version'), changed('version', to=[1, 1]), changed('version', to=[0, 2]), changed('id'), changed('meshes'), changed('materials'), changed('nodes'), changed('animations'),
          changed('meshes', 0, 'attributes'), changed('meshes', 0, 'attributes', to=['POSITION', 'SMELL']), changed('meshes', 0, 'vertices'), changed('meshes', 0, 'parts'),
          changed('meshes', 0, 'parts', 0, 'id'), changed('meshes', 0, 'parts', 1, 'id', to='all'), changed('meshes', 0, 'parts', 0, 'type'), changed('meshes', 0, 'parts', 0, 'type', to='BLOB'),
          changed('meshes', 0, 'parts', 0, 'type', to='TRIANGLE_STRIP'), changed('meshes', 0, 'parts', 0, 'type', to='LINES'), changed('meshes', 0, 'parts', 0, 'indices'),
          changed('materials', 0, 'id'), changed('materials', 0, 'diffuse', to=[1, 1]), changed('materials', 0, 'diffuse', to=[1, 1, 0, 0]), changed('materials', 2, 'textures', 0, 'id'), changed('materials', 2, 'textures', 0, 'filename'),
          changed('materials', 2, 'textures', 0, 'type'), changed('materials', 2, 'textures', 0, 'uvScaling', to=[1]), changed('materials', 2, 'textures', to=[]),
          changed('nodes', 0, 'id'), changed('nodes', 0, 'translation', to=[1]), changed('nodes', 0, 'rotation', to=[1, 2, 3]), changed('nodes', 0, 'scale', to=[1]),
          changed('nodes', 0, 'parts', 0, 'meshpartid'), changed('nodes', 0, 'parts', 1, 'materialid'), changed('nodes', 0, 'parts', 0, 'bones', 0, 'node'), changed('nodes', 0, 'parts', 0, 'bones', 0, 'scale', to=[1]),
          changed('nodes', 0, 'parts', 0, 'bones', to=[]), changed('animations', 0, 'id'), changed('animations', 0, 'bones', 0, 'boneId')]
UNFIT = [changed('nodes', 0, 'parts', 0, 'materialid', to='gone'), changed('nodes', 0, 'parts', 0, 'meshpartid', to='gone'), changed('nodes', 0, 'parts', 0, 'bones', 0, 'node', to='gone')]
SQUARE = 'v 0 0 0\nv 1 0 0\nv 1 1 0.5\nv 0 1 -2e0\nvt 0 0.25\nvt 1 1\nvn 0 0 1\nvn 0 1 0\n'
PAINT = '# paint\nnewmtl m.one\nKa 0.1 0.2 0.3\nKd 1 0 0 0.5\nKs 0 1 0\nTr 0.5\nNs 12\nmap_Kd a.png\nmap_Ka b.png\n\n\tnewmtl two\nd 0.75\nmap_d a.png\nmap_Ks b.png\nmap_Ns a.png\nbump x.png\nnewmtl\nkd 0 0 1\n'
OBJECTS = ['f 1 2 3\n', 'f 1 2 3 4\n', 'f 1/1 2/2 3/1 4/2\n', 'f 1//1 2//2 3//1\n', 'f 1/1/2 2/2/1 3/1/1\nf 1/1/2 3/2/2 4/1/2\n', 'f 1 2\n', 'f 1/ 2/ 3/\n', '',
           'mtllib p.mtl\nusemtl m.one\nf 1/1 2/2 3/1\ng second part\nusemtl two\nf 2/1 3/1 4/1\no box\nf 1 2 3\ng second\nf 1/1 2/1 4/1\ng\nf 1/2 2/2 3/2\n', 'mtllib gone.mtl\nusemtl\nf 1 2 3\n', 'usemtl red\nf 1 2 3\nusemtl blue\ng x\nusemtl red\nf 1 2 3\n',
           '# note\n  f 1 2 3\n\n   f 1 2 4\nf\t2\t3\t4\nzz top\nvp 1 2\n', 'f 1 2 3\n \nf 2 3 4\n', 'F 1 2 3\nG up\nF 1 2 4\n', 'f +1 2 3\n', 'mtllib p.mtl\nusemtl none\nf 1 2 3\n']
BAD = ['f 1 2 9\n', 'f 1 2 x\n', 'f 1 2 1.5\n', 'f -1 -2 -3\n', 'f 1 2/1 3\n', 'f 1/1 2 3\n', 'f 1/9 2 3\n', 'f / 2 3\n', 'f 0 1 2\n', 'v 1 2\nf 1 2 3\n', 'v 1 2 x\n', 'vn 1\n', 'vt x 1\n', 'mtllib\n', 'f 99999999999 1 2\n', 'f 1/1 2/1 3/1\nf 1 2 3\n', 'f 1 2 3\nf 1/1 2/1 3/1\n']
PAINTS = ['', 'newmtl a\n', 'Kd 1 1\n', 'Kd 1 x 1\n', 'map_kd\n', ' \n', '\t \nnewmtl q\n', 'd\n', 'newmtl one\nnewmtl one\nKd 0 0 0\n', '  newmtl hidden\nKa 1 1 1\n']


def fixtures():
    reader = 'new G3dModelLoader(new JsonReader())'
    images = IMAGE
    shape = f'g.write("a.g3dj",{quoted(json.dumps(SHAPE))}); '
    binary = f'g.file("a.g3db","{packed(SHAPE).hex()}"); '
    old = f'g.write("a.g3dj",{quoted(json.dumps(OLD))}); '
    json_file, obj_file = 'var f=g.file("a.g3dj",null); ', 'var f=g.file("a.obj",null); '
    paint = f'g.write("p.mtl",{quoted(PAINT)}); '
    parse, both = f'parseModel({FILE})', f'loadModelData({FILE},{PARAMS})'
    make = f'<init>({READER})'

    for text in (shape, old):
        yield JSON, parse, BEGIN+text+json_file+f'g.read({reader}.parseModel(f));'+END
        yield JSON, both, BEGIN+text+json_file+f'g.read({reader}.loadModelData(f,null));'+END
        yield JSON, make, BEGIN+text+json_file+f'var l={reader}; g.read(l.loadModelData(f));'+END
    yield JSON, make, BEGIN+binary+'g.read(new G3dModelLoader(new UBJsonReader()).loadModelData(g.file("a.g3db",null)));'+END
    yield JSON, f'<init>({READER},{RESOLVER})', BEGIN+shape+'var l=new G3dModelLoader(new JsonReader(),g.finds()); g.log+=g.clean(l.resolve("x").path()); g.read(l.loadModelData(l.resolve("a.g3dj")));'+END
    yield JSON, f'<init>({READER},{RESOLVER})', BEGIN+safe('new G3dModelLoader(new JsonReader(),null).resolve("x");')+END
    for broken in BROKEN:
        yield JSON, parse, BEGIN+f'g.write("a.g3dj",{quoted(json.dumps(broken))}); '+json_file+safe(f'g.read({reader}.parseModel(f));')+END
    yield JSON, parse, BEGIN+safe(f'{reader}.parseModel(g.file("gone.g3dj",null));').replace('g.fault(e)', '"gone"')+END

    for text, file, maker in ((shape, json_file, reader), (old, json_file, reader), (paint+f'g.write("a.obj",{quoted(SQUARE+OBJECTS[8])}); ', obj_file, 'new ObjLoader()')):
        params = 'ObjLoaderParameters' if 'Obj' in maker else 'ModelParameters'
        whole = BEGIN+images+text+file+f'var l={maker}; '
        end = ' g.log+="|"; m.dispose();'+END
        yield BASE, f'loadModel({FILE})', whole+'var m=l.loadModel(f); g.built(m);'+end
        yield BASE, f'loadModel({FILE},{PARAMS})', whole+f'var m=l.loadModel(f,new {params}()); g.built(m);'+end
        yield BASE, f'loadModel({FILE},{PROVIDER})', whole+'var m=l.loadModel(f,g.images()); g.built(m);'+end
        yield BASE, f'loadModel({FILE},{PROVIDER},{PARAMS})', whole+f'var m=l.loadModel(f,g.images(),new {params}()); g.built(m);'+end
        yield BASE, f'loadModelData({FILE})', whole+'g.read(l.loadModelData(f));'+END
        yield BASE, both, whole+f'g.read(l.loadModelData(f,new {params}()));'+END
        yield BASE, f'getDependencies({TEXT},{FILE},{PARAMS})', whole+'g.needs(l.getDependencies("x",f,null)); var p=new '+params+'(); p.textureParameter.genMipMaps=true; g.needs(l.getDependencies("x",f,p));'+END
        yield MODEL, f'<init>({DATA})', whole+'var m=new Model(l.loadModelData(f)); g.built(m);'+end
        yield MODEL, f'<init>({DATA},{PROVIDER})', whole+'var m=new Model(l.loadModelData(f),g.images()); g.built(m);'+end
    for broken in UNFIT:
        yield MODEL, f'<init>({DATA},{PROVIDER})', BEGIN+f'g.write("a.g3dj",{quoted(json.dumps(broken))}); '+json_file+safe(f'g.built(new Model({reader}.loadModelData(f),g.images()));')+END
    yield MODEL, f'<init>({DATA},{PROVIDER})', BEGIN+'var m=new Model(new ModelData(),g.images()); g.built(m);'+END

    for text in OBJECTS:
        file = BEGIN+paint+f'g.write("a.obj",{quoted(SQUARE+text)}); '+obj_file
        yield OBJ, f'loadModelData({FILE},{FLIPPED})', file+'var l=new ObjLoader(); g.read(l.loadModelData(f,null)); g.read(l.loadModelData(f,null));'+END
        yield OBJ, f'loadModelData({FILE},{FLIPPED})', file+'g.read(new ObjLoader().loadModelData(f,new ObjLoaderParameters(true)));'+END
    for text in BAD:
        yield OBJ, f'loadModelData({FILE},{FLIPPED})', BEGIN+f'g.write("a.obj",{quoted(SQUARE+text)}); '+obj_file+safe('g.read(new ObjLoader().loadModelData(f,null));')+END
    for text in PAINTS:
        yield OBJ, f'loadModelData({FILE},{FLIPPED})', BEGIN+f'g.write("p.mtl",{quoted(text)}); g.write("a.obj",{quoted(SQUARE+"mtllib p.mtl"+chr(10)+"usemtl one"+chr(10)+"f 1 2 3"+chr(10))}); '+obj_file+safe('g.read(new ObjLoader().loadModelData(f,null));')+END
    colored = BEGIN+images+paint+f'g.write("a.obj",{quoted(SQUARE+OBJECTS[8])}); '+obj_file
    yield OBJ, '<init>()', colored+'var l=new ObjLoader(); g.read(l.loadModelData(f));'+END
    yield OBJ, '<init>()', BEGIN+safe('new ObjLoader().resolve("x");')+END
    yield OBJ, f'<init>({RESOLVER})', colored+'var l=new ObjLoader(g.finds()); g.read(l.loadModelData(l.resolve("a.obj")));'+END
    for flip in ('true', 'false'):
        yield OBJ, f'loadModel({FILE},boolean)', colored+f'var m=new ObjLoader().loadModel(f,{flip}); g.built(m); m.dispose();'+END
    yield OBJ, 'logWarning', BEGIN+'g.log+=ObjLoader.logWarning+""; ObjLoader.logWarning=true; g.log+=ObjLoader.logWarning+""; ObjLoader.logWarning=false;'+END

    model = f'com.badlogic.gdx.assets.AssetManager,{TEXT},{FILE},{PARAMS}'
    for name, text in (('a.g3dj', images+shape), ('a.g3db', images+binary), ('a.obj', images+paint+f'g.write("a.obj",{quoted(SQUARE+OBJECTS[8])}); ')):
        load = BEGIN+text+f'var m=g.manager(true); m.load("{name}",Model.class); m.finishLoading(); '
        yield BASE, f'loadSync({model})', load+f'var o=m.get("{name}",Model.class); g.built(o); g.report(m); m.unload("{name}"); g.report(m);'+END
        yield BASE, f'loadAsync({model})', load+'g.report(m); m.dispose();'+END
        yield BASE, f'loadSync({model})', BEGIN+text+f'var m=g.manager(true); var p=new {"ObjLoaderParameters" if "obj" in name else "ModelParameters"}(); p.textureParameter.genMipMaps=true; m.load("{name}",Model.class,p); m.finishLoading(); g.built(m.get("{name}",Model.class)); m.dispose();'+END
    yield BASE, f'loadSync({model})', BEGIN+'g.log+=g.models("x").loadSync(null,"x",null,null)==null;'+END
    yield BASE, f'loadAsync({model})', BEGIN+'g.models("x").loadAsync(null,"x",null,null);'+END
    yield BASE, f'<init>({RESOLVER})', BEGIN+'var l=g.models("own"); g.log+=g.clean(l.resolve("q").path()); var f=g.file("z",null); g.read(l.loadModelData(f)); g.built(l.loadModel(f)); g.needs(l.getDependencies("z",f,null));'+END
    yield BASE, f'<init>({RESOLVER})', BEGIN+'var l=g.models("none"); var f=g.file("z",null); g.log+=(l.loadModelData(f)==null)+""+(l.loadModel(f)==null)+l.getDependencies("z",f,null).size;'+END
    loaded = BEGIN+images+'var m=g.manager(true); m.load("a.png",Texture.class); m.finishLoading(); '
    yield HELD, f'<init>({MANAGER})', loaded+'var p=new AssetTextureProvider(m); g.log+=(p.load("a.png")==m.get("a.png",Texture.class))+"";'+END
    yield HELD, f'load({TEXT})', loaded+'var p=new AssetTextureProvider(m); g.log+=g.look(p.load("a.png")); '+safe('p.load("b.png");')+END
    yield HELD, 'assetManager', loaded+'var p=new AssetTextureProvider(m); g.log+=(p.assetManager==m)+"";'+END


def type_checks():
    for owner, i in ((BASE, 0), (OBJ, 1), (HELD, 2)):
        yield owner, TYPE, f'new FileModelTrace().called({i+6})'


def cases():
    for i, (owner, member, _) in enumerate(fixtures()):
        yield owner, member, f'modelFileCase{i}()'
    yield from type_checks()


def ts(body):
    return convert(body).replace('(m.get("a.obj",Model) as any)', 'm.get("a.obj",Model)')


def helpers(language):
    java = language == 'java'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object modelFileCase{i}() {{ {body} }}\n' if java else f'function modelFileCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.assets.loaders.FileHandleResolver;
import com.badlogic.gdx.assets.loaders.ModelLoader;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g3d.*;
import com.badlogic.gdx.graphics.g3d.attributes.*;
import com.badlogic.gdx.graphics.g3d.loader.ObjLoader;
import com.badlogic.gdx.graphics.g3d.model.*;
import com.badlogic.gdx.graphics.g3d.model.data.*;
import com.badlogic.gdx.graphics.g3d.utils.*;
import com.badlogic.gdx.math.*;
import com.badlogic.gdx.utils.*;
public final class FileModelTrace extends AssetTrace {
    private void add(Object... parts) { for (Object p : parts) log += p + " "; }
    private String of(Color c) { return c == null ? "-" : n(c.r) + "," + n(c.g) + "," + n(c.b) + "," + n(c.a); }
    private String of(Vector2 v) { return v == null ? "-" : n(v.x) + "," + n(v.y); }
    private String of(Vector3 v) { return v == null ? "-" : n(v.x) + "," + n(v.y) + "," + n(v.z); }
    private String of(Quaternion v) { return v == null ? "-" : n(v.x) + "," + n(v.y) + "," + n(v.z) + "," + n(v.w); }
    private String of(Object v) { return v instanceof Vector3 ? of((Vector3)v) : of((Quaternion)v); }
    private String of(Matrix4 m) { String out = ""; for (float v : m.val) out += n(v) + ","; return out; }
    private void bones(ArrayMap<String, Matrix4> map) { if (map == null) { add("nobones"); return; } for (int i = 0; i < map.size; i++) add(map.getKeyAt(i), of(map.getValueAt(i))); }
    private void frames(String name, Array list) { if (list == null) { add(name, "-"); return; } add(name, list.size); for (Object k : list) { ModelNodeKeyframe f = (ModelNodeKeyframe)k; add(n(f.keytime), of(f.value)); } }
    private void moves(String name, Array list) { if (list == null) { add(name, "-"); return; } add(name, list.size); for (Object k : list) { NodeKeyframe f = (NodeKeyframe)k; add(n(f.keytime), of(f.value)); } }
    private void node(ModelNode node) {
        add("node", node.id, of(node.translation), of(node.rotation), of(node.scale), node.meshId);
        if (node.parts == null) add("noparts"); else for (ModelNodePart p : node.parts) { add("use", p.meshPartId, p.materialId); bones(p.bones); }
        if (node.children == null) add("alone"); else { add("("); for (ModelNode c : node.children) node(c); add(")"); }
    }
    public void read(ModelData d) {
        if (d == null) { log += "nothing;"; return; }
        add(d.id, d.version[0], d.version[1]);
        for (ModelMesh m : d.meshes) {
            add("mesh", m.id); for (VertexAttribute a : m.attributes) add(a.usage, a.numComponents, a.alias, a.unit);
            for (float v : m.vertices) add(n(v));
            for (ModelMeshPart p : m.parts) { add("part", p.id, p.primitiveType); for (short i : p.indices) add(i); }
        }
        for (ModelMaterial m : d.materials) {
            add("material", m.id, of(m.ambient), of(m.diffuse), of(m.specular), of(m.emissive), of(m.reflection), n(m.shininess), n(m.opacity));
            if (m.textures == null) add("bare"); else for (ModelTexture t : m.textures) add(t.id, clean(t.fileName), t.usage, of(t.uvTranslation), of(t.uvScaling));
        }
        for (ModelNode node : d.nodes) node(node);
        for (ModelAnimation a : d.animations) { add("animation", a.id); for (ModelNodeAnimation m : a.nodeAnimations) { add(m.nodeId); frames("t", m.translation); frames("r", m.rotation); frames("s", m.scaling); } }
        log += ";";
    }
    private void node(Node node) {
        add("node", node.id, of(node.translation), of(node.rotation), of(node.scale), of(node.localTransform), of(node.globalTransform), node.inheritTransform, node.isAnimated);
        for (NodePart p : node.parts) {
            add("use", p.meshPart.id, p.material.id, p.enabled, p.bones == null);
            if (p.invBoneBindTransforms != null) for (int i = 0; i < p.invBoneBindTransforms.size; i++) { Node key = p.invBoneBindTransforms.getKeyAt(i); add(key == null ? "null" : key.id, of(p.invBoneBindTransforms.getValueAt(i))); }
        }
        add("("); for (Node c : node.getChildren()) node(c); add(")");
    }
    public void built(Model m) {
        if (m == null) { log += "nothing;"; return; }
        for (Mesh mesh : m.meshes) {
            add("mesh", mesh.getNumVertices(), mesh.getNumIndices(), mesh.getMaxVertices(), mesh.getMaxIndices()); for (VertexAttribute a : mesh.getVertexAttributes()) add(a.usage, a.numComponents, a.alias, a.unit, a.offset);
            float[] v = new float[mesh.getNumVertices() * mesh.getVertexSize() / 4]; mesh.getVertices(v); for (float x : v) add(n(x));
            short[] s = new short[mesh.getNumIndices()]; if (s.length > 0) mesh.getIndices(s); for (short i : s) add(i);
        }
        for (MeshPart p : m.meshParts) add("part", p.id, p.primitiveType, p.offset, p.size, m.meshes.indexOf(p.mesh, true), of(p.center), of(p.halfExtents), n(p.radius));
        for (Material mat : m.materials) {
            add("material", mat.id, mat.size());
            for (Attribute a : mat) {
                add(Attribute.getAttributeAlias(a.type));
                if (a instanceof ColorAttribute) add(of(((ColorAttribute)a).color));
                else if (a instanceof FloatAttribute) add(n(((FloatAttribute)a).value));
                else if (a instanceof BlendingAttribute) add(((BlendingAttribute)a).sourceFunction, ((BlendingAttribute)a).destFunction, n(((BlendingAttribute)a).opacity), ((BlendingAttribute)a).blended);
                else { TextureAttribute t = (TextureAttribute)a; add(n(t.offsetU), n(t.offsetV), n(t.scaleU), n(t.scaleV), t.textureDescription.minFilter, t.textureDescription.magFilter, t.textureDescription.uWrap, t.textureDescription.vWrap, look(t.textureDescription.texture)); }
            }
        }
        for (Node node : m.nodes) node(node);
        for (Animation a : m.animations) { add("animation", a.id, n(a.duration)); for (NodeAnimation x : a.nodeAnimations) { add(x.node.id); moves("t", x.translation); moves("r", x.rotation); moves("s", x.scaling); } }
        int held = 0, images = 0; for (Disposable d : m.getManagedDisposables()) { held++; if (d instanceof Texture) images++; }
        add("held", held, images); log += ";";
    }
    public FileHandleResolver finds() { return name -> name.startsWith("/") ? com.badlogic.gdx.Gdx.files.absolute(name) : file(name, null); }
    public TextureProvider images() { return name -> { say("image " + clean(name)); return new Texture(2, 2, Pixmap.Format.RGB565); }; }
    public ModelLoader<ModelLoader.ModelParameters> models(String mark) {
        return new ModelLoader<ModelLoader.ModelParameters>(finds()) {
            public ModelData loadModelData(FileHandle file, ModelLoader.ModelParameters p) {
                say(mark + clean(file.path()) + (p == null)); if (mark.equals("none")) return null;
                ModelData d = new ModelData(); ModelNode node = new ModelNode(); node.id = mark; d.nodes.add(node); d.id = "made"; return d;
            }
        };
    }
    public String called(int i) { return i < 6 ? super.called(i) : new Class<?>[] {ModelLoader.class, ObjLoader.class, TextureProvider.AssetTextureProvider.class}[i - 6].getSimpleName(); }
}
"""

TS = r"""
export class FileModelTrace extends AssetTrace {
    put(...parts:any[]):void { for(const p of parts) this.log+=p+" "; }
    of(v:any):string { return v===null ? "-" : v.val!==undefined ? Array.from(v.val as number[]).map(x=>this.n(x)+",").join("") : v.r!==undefined ? this.of4(v.r,v.g,v.b,v.a) : v.w!==undefined ? this.of4(v.x,v.y,v.z,v.w) : v.z!==undefined ? this.of4(v.x,v.y,v.z) : this.of4(v.x,v.y); }
    of4(...v:number[]):string { return v.map(x=>this.n(x)).join(","); }
    bonesOf(map:any):void { if(map===null) { this.put("nobones"); return; } for(let i=0;i<map.size;i++) this.put(map.getKeyAt(i),this.of(map.getValueAt(i))); }
    frames(name:string,list:any):void { if(list===null) { this.put(name,"-"); return; } this.put(name,list.size); for(let i=0;i<list.size;i++) { const f=list.get(i); this.put(this.n(f.keytime),this.of(f.value)); } }
    nodeData(node:any):void {
        this.put("node",node.id,this.of(node.translation),this.of(node.rotation),this.of(node.scale),node.meshId);
        if(node.parts===null) this.put("noparts"); else for(const p of node.parts) { this.put("use",p.meshPartId,p.materialId); this.bonesOf(p.bones); }
        if(node.children===null) this.put("alone"); else { this.put("("); for(const c of node.children) this.nodeData(c); this.put(")"); }
    }
    read(d:any):void {
        if(d===null) { this.log+="nothing;"; return; }
        this.put(d.id,d.version[0],d.version[1]);
        for(let i=0;i<d.meshes.size;i++) { const m=d.meshes.get(i);
            this.put("mesh",m.id); for(const a of m.attributes) this.put(a.usage,a.numComponents,a.alias,a.unit);
            for(const v of m.vertices) this.put(this.n(v));
            for(const p of m.parts) { this.put("part",p.id,p.primitiveType); for(const k of p.indices) this.put(k); }
        }
        for(let i=0;i<d.materials.size;i++) { const m=d.materials.get(i);
            this.put("material",m.id,this.of(m.ambient),this.of(m.diffuse),this.of(m.specular),this.of(m.emissive),this.of(m.reflection),this.n(m.shininess),this.n(m.opacity));
            if(m.textures===null) this.put("bare"); else for(let k=0;k<m.textures.size;k++) { const t=m.textures.get(k); this.put(t.id,this.clean(t.fileName),t.usage,this.of(t.uvTranslation),this.of(t.uvScaling)); }
        }
        for(let i=0;i<d.nodes.size;i++) this.nodeData(d.nodes.get(i));
        for(let i=0;i<d.animations.size;i++) { const a=d.animations.get(i); this.put("animation",a.id); for(let k=0;k<a.nodeAnimations.size;k++) { const m=a.nodeAnimations.get(k); this.put(m.nodeId); this.frames("t",m.translation); this.frames("r",m.rotation); this.frames("s",m.scaling); } }
        this.log+=";";
    }
    nodeBuilt(node:any):void {
        this.put("node",node.id,this.of(node.translation),this.of(node.rotation),this.of(node.scale),this.of(node.localTransform),this.of(node.globalTransform),node.inheritTransform,node.isAnimated);
        for(let i=0;i<node.parts.size;i++) { const p=node.parts.get(i), map=p.invBoneBindTransforms;
            this.put("use",p.meshPart.id,p.material.id,p.enabled,p.bones===null);
            if(map!==null) for(let k=0;k<map.size;k++) { const key=map.getKeyAt(k); this.put(key===null ? "null" : key.id,this.of(map.getValueAt(k))); }
        }
        this.put("("); for(const it=node.getChildren().iterator();it.hasNext();) this.nodeBuilt(it.next()); this.put(")");
    }
    built(m:any):void {
        if(m===null) { this.log+="nothing;"; return; }
        for(let i=0;i<m.meshes.size;i++) { const mesh=m.meshes.get(i);
            this.put("mesh",mesh.getNumVertices(),mesh.getNumIndices(),mesh.getMaxVertices(),mesh.getMaxIndices()); const all=mesh.getVertexAttributes(); for(let q=0;q<all.size();q++) { const a=all.get(q); this.put(a.usage,a.numComponents,a.alias,a.unit,a.offset); }
            const v:number[]=new Array(mesh.getNumVertices()*mesh.getVertexSize()/4).fill(0); mesh.getVertices(v); for(const x of v) this.put(this.n(x));
            const s:number[]=new Array(mesh.getNumIndices()).fill(0); if(s.length>0) mesh.getIndices(s); for(const k of s) this.put(k);
        }
        for(let i=0;i<m.meshParts.size;i++) { const p=m.meshParts.get(i); this.put("part",p.id,p.primitiveType,p.offset,p.size,m.meshes.indexOf(p.mesh,true),this.of(p.center),this.of(p.halfExtents),this.n(p.radius)); }
        for(let i=0;i<m.materials.size;i++) { const mat=m.materials.get(i);
            this.put("material",mat.id,mat.size());
            for(const it=mat.iterator();it.hasNext();) { const a=it.next();
                this.put(MaterialAttribute.getAttributeAlias(a.type));
                if(a.color!==undefined) this.put(this.of(a.color));
                else if(a.value!==undefined) this.put(this.n(a.value));
                else if(a.sourceFunction!==undefined) this.put(a.sourceFunction,a.destFunction,this.n(a.opacity),a.blended);
                else { const t=a.textureDescription; this.put(this.n(a.offsetU),this.n(a.offsetV),this.n(a.scaleU),this.n(a.scaleV),t.minFilter,t.magFilter,t.uWrap,t.vWrap,this.look(t.texture)); }
            }
        }
        for(let i=0;i<m.nodes.size;i++) this.nodeBuilt(m.nodes.get(i));
        for(let i=0;i<m.animations.size;i++) { const a=m.animations.get(i); this.put("animation",a.id,this.n(a.duration)); for(let k=0;k<a.nodeAnimations.size;k++) { const x=a.nodeAnimations.get(k); this.put(x.node.id); this.frames("t",x.translation); this.frames("r",x.rotation); this.frames("s",x.scaling); } }
        let held=0,images=0; for(const it=m.getManagedDisposables().iterator();it.hasNext();) { const d=it.next(); held++; if(d.getTextureData!==undefined) images++; }
        this.put("held",held,images); this.log+=";";
    }
    finds():any { return {resolve:(name:string)=>name.startsWith("/") ? (Gdx as any).files.absolute(name) : this.file(name,null)}; }
    images():any { return {load:(name:string)=>{ this.say("image "+this.clean(name)); return new AssetTexture(2,2,FileFormat.RGB565); }}; }
    models(mark:string):any {
        const l:any=new ModelLoader(this.finds());
        l.loadModelData=(file:any,p?:any)=>{
            this.say(mark+this.clean(file.path())+(p===null||p===undefined)); if(mark==="none") return null;
            const d:any=new FileModelData(), node:any=new FileModelNode(); node.id=mark; d.nodes.add(node); d.id="made"; return d;
        };
        return l;
    }
    called(i:number):string { return i<6 ? super.called(i) : ClassReflection.getSimpleName(([ModelLoader,ObjLoader,AssetTextureProvider] as any[])[i-6]); }
}
"""


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/FileModelTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    head = (f'import {{ModelLoader, ObjLoader}} from {M}assets.c";\nimport {{AssetTextureProvider}} from {M}framebuffers.c";\nimport {{Format as FileFormat}} from {M}contracts.c";\n'
            f'import {{Attribute as MaterialAttribute, ModelData as FileModelData, ModelNode as FileModelNode}} from {M}records.c";\n')
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.FileModelTrace gl-trace.ts\n')
    java = 'import probes.FileModelTrace;\n'+''.join(f'import {n.replace("$", ".")};\n' for n in (BASE, OBJ, HELD))
    return java, f'import {{FileModelTrace}} from "./gl-trace.ts";\nimport {{ModelLoader, G3dModelLoader, ObjLoader}} from {M}assets.c";\nimport {{AssetTextureProvider}} from {M}framebuffers.c";\n'
