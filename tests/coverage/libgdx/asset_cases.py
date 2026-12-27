"""Asset loader, texture atlas and graphics configuration behavior."""
import re

PACKAGE = 'com.badlogic.gdx.'
CLASSES = (
    'assets.loaders.TextureLoader$TextureParameter',
    'assets.loaders.CubemapLoader$CubemapParameter',
    'assets.loaders.BitmapFontLoader$BitmapFontParameter',
    'assets.loaders.TextureAtlasLoader$TextureAtlasParameter',
    'assets.loaders.ParticleEffectLoader$ParticleEffectParameter',
    'assets.loaders.ShaderProgramLoader$ShaderProgramParameter',
    'assets.loaders.ModelLoader$ModelParameters',
    'graphics.g3d.loader.ObjLoader$ObjLoaderParameters',
    'assets.loaders.SkinLoader$SkinParameter',
    'graphics.g2d.PolygonRegionLoader$PolygonRegionParameters',
    'maps.tiled.BaseTiledMapLoader$Parameters',
    'graphics.g2d.PixmapPackerIO$SaveParameters',
    'graphics.g2d.TextureAtlas$TextureAtlasData$Page',
    'graphics.g2d.TextureAtlas$TextureAtlasData$Region',
    'graphics.g2d.PixmapPacker$Bounds',
    'assets.loaders.resolvers.ResolutionFileResolver$Resolution',
    'Graphics$BufferFormat',
    'utils.JsonValue$PrettyPrintSettings',
    'graphics.g3d.shaders.DefaultShader$Config',
)
OWNERS = {path.split('$')[-1]: PACKAGE + path for path in CLASSES}
IMPORTS = [(owner.replace('$', '.'), 'records.c') for owner in OWNERS.values()]
IMPORTS.extend((PACKAGE + name, 'contracts.c') for name in (
    'graphics.Texture.TextureFilter', 'graphics.Texture.TextureWrap', 'graphics.Pixmap.Format',
    'graphics.g2d.PixmapPackerIO.ImageFormat', 'utils.JsonWriter.OutputType'))
IMPORTS.append((PACKAGE + 'utils.ObjectMap', 'collections.c'))

FIELDS = {
    'TextureParameter': {'format': 'Format',
     'genMipMaps': 'boolean',
     'magFilter': 'TextureFilter',
     'minFilter': 'TextureFilter',
     'wrapU': 'TextureWrap',
     'wrapV': 'TextureWrap'},
    'CubemapParameter': {'format': 'Format',
     'magFilter': 'TextureFilter',
     'minFilter': 'TextureFilter',
     'wrapU': 'TextureWrap',
     'wrapV': 'TextureWrap'},
    'BitmapFontParameter': {'atlasName': 'String',
     'flip': 'boolean',
     'genMipMaps': 'boolean',
     'magFilter': 'TextureFilter',
     'minFilter': 'TextureFilter'},
    'TextureAtlasParameter': {'flip': 'boolean'},
    'ParticleEffectParameter': {'atlasFile': 'String', 'atlasPrefix': 'String'},
    'ShaderProgramParameter': {'fragmentFile': 'String',
     'logOnCompileFailure': 'boolean',
     'prependFragmentCode': 'String',
     'prependVertexCode': 'String',
     'vertexFile': 'String'},
    'ObjLoaderParameters': {'flipV': 'boolean'},
    'PolygonRegionParameters': {'readerBuffer': 'int', 'texturePrefix': 'String'},
    'Parameters': {'convertObjectToTileSpace': 'boolean',
     'flipY': 'boolean',
     'forceTextureFilters': 'boolean',
     'generateMipMaps': 'boolean',
     'projectFilePath': 'String',
     'textureMagFilter': 'TextureFilter',
     'textureMinFilter': 'TextureFilter'},
    'SaveParameters': {'format': 'ImageFormat',
     'magFilter': 'TextureFilter',
     'minFilter': 'TextureFilter',
     'useIndexes': 'boolean'},
    'Page': {'format': 'Format',
     'height': 'float',
     'magFilter': 'TextureFilter',
     'minFilter': 'TextureFilter',
     'name': 'String',
     'pma': 'boolean',
     'uWrap': 'TextureWrap',
     'useMipMaps': 'boolean',
     'vWrap': 'TextureWrap',
     'width': 'float'},
    'Region': {'degrees': 'int',
     'flip': 'boolean',
     'height': 'int',
     'index': 'int',
     'left': 'int',
     'name': 'String',
     'offsetX': 'float',
     'offsetY': 'float',
     'originalHeight': 'int',
     'originalWidth': 'int',
     'rotate': 'boolean',
     'top': 'int',
     'width': 'int'},
    'Bounds': {'height': 'int', 'width': 'int', 'x': 'int', 'y': 'int'},
    'PrettyPrintSettings': {'outputType': 'OutputType', 'singleLineColumns': 'int', 'wrapNumericArrays': 'boolean'},
    'Config': {'defaultCullFace': 'int',
     'defaultDepthFunc': 'int',
     'fragmentShader': 'String',
     'ignoreUnimplemented': 'boolean',
     'numBoneWeights': 'int',
     'numBones': 'int',
     'numDirectionalLights': 'int',
     'numPointLights': 'int',
     'numSpotLights': 'int',
     'vertexShader': 'String'},
}

ASSIGNMENTS = {
    'int': '-1493', 'float': '3.123456789f', 'String': '"textures/木.atlas"',
    'TextureFilter': 'TextureFilter.Linear', 'TextureWrap': 'TextureWrap.Repeat',
    'Format': 'Format.RGB565', 'ImageFormat': 'ImageFormat.CIM', 'OutputType': 'OutputType.minimal',
}


def scalar_cases():
    for name, fields in FIELDS.items():
        start = f'var a = new {name}(); '
        for field, typ in fields.items():
            ref = f'a.{field}'
            if typ == 'boolean':
                observe = f'{ref} ? 1 : 0'
            elif typ in ('int', 'float'):
                observe = ref
            elif typ == 'String':
                observe = f'{ref} == null ? "(nil)" : {ref}'
            else:
                observe = f'{ref} == null ? -1 : {ref}.ordinal()'
            yield name, '<init>()', start + f'return {observe};'
            for value in (('true', 'false') if typ == 'boolean' else (ASSIGNMENTS[typ],)):
                yield name, field, start + f'{ref} = {value}; return {observe};'
            if typ not in ('boolean', 'String', 'int', 'float'):
                yield name, field, start + f'return {ref} == null || {ref} == {typ}.values()[{ref}.ordinal()] ? 1 : 0;'


def fixtures():
    yield from scalar_cases()
    for owner, field in [('TextureAtlasParameter', 'flip'), ('ObjLoaderParameters', 'flipV')]:
        for value in ('true', 'false'):
            yield owner, '<init>(boolean)', f'return new {owner}({value}).{field} ? 1 : 0;'
    for owner in ('ModelParameters', 'ObjLoaderParameters'):
        model = f'var a = new {owner}(); var b = new {owner}(); '
        for key in ('minFilter', 'magFilter', 'wrapU', 'wrapV'):
            yield owner, '<init>()', model + f'var value = a.textureParameter.{key}; return value == null ? -1 : value.ordinal();'
        yield owner, '<init>()', model + 'a.textureParameter.genMipMaps = true; return b.textureParameter.genMipMaps ? 1 : 0;'
    yield 'ModelParameters', 'textureParameter', ('var m = new ModelParameters(); var t = new TextureParameter(); '
                                                  'm.textureParameter = t; t.genMipMaps = true; return m.textureParameter.genMipMaps ? 1 : 0;')
    yield 'SkinParameter', '<init>()', 'var a = new SkinParameter(); return a.resources == null && a.textureAtlasPath == null ? 1 : 0;'
    yield 'SkinParameter', '<init>(java.lang.String)', 'return new SkinParameter("icons.atlas").textureAtlasPath;'
    for prefix, signature in [('', ''), ('"skin.atlas",', 'java.lang.String,')]:
        state = f'var m = new ObjectMap(); var a = new SkinParameter({prefix}m); m.put("theme",123); '
        yield 'SkinParameter', f'<init>({signature}{PACKAGE}utils.ObjectMap)', state + 'return a.resources == m ? 1 : 0;'
        yield 'SkinParameter', 'resources', state + 'return a.resources == null ? -1 : a.resources.size;'
        yield 'SkinParameter', 'textureAtlasPath', state + 'return a.textureAtlasPath == null ? "empty" : a.textureAtlasPath;'
    state = 'var p = new PolygonRegionParameters(); '
    yield 'PolygonRegionParameters', 'textureExtensions', state + 'return p.textureExtensions.length;'
    for i in range(14):
        yield 'PolygonRegionParameters', 'textureExtensions', state + f'return p.textureExtensions[{i}];'
    yield 'PolygonRegionParameters', 'textureExtensions', state + 'p.textureExtensions[0] = "gif"; return new PolygonRegionParameters().textureExtensions[0];'
    new = 'var r = new Region(); '
    yield 'Region', 'page', new + 'var page = new Page(); r.page = page; page.width = 73; return r.page == null ? -1 : r.page.width;'
    names = new + 'var names = new String[]{"pad","split","pad","木"}; var values = new int[][]{{3,5},{7,9},{8,2},{15,7}}; r.names = names; r.values = values; '
    yield 'Region', 'names', names + 'names[0] = "corner"; return r.names == null ? "" : r.names[0];'
    yield 'Region', 'values', names + 'values[0][0] = -5; return r.values == null ? 0 : r.values[0][0];'
    for key in ('pad', 'split', 'Pad', 'missing', '木'):
        yield 'Region', 'findValue(java.lang.String)', names + f'var v = r.findValue("{key}"); return v == null ? -1 : v[0];'
    yield 'Region', 'findValue(java.lang.String)', new + 'return r.findValue("pad") == null ? 1 : 0;'
    yield 'Region', 'findValue(java.lang.String)', names + 'var v = r.findValue("split"); if (v == null) return -1; v[0] = 77; return values[1][0];'
    for change in ('r.values = null;', 'r.values = new int[][]{{7,9}};'):
        yield 'Region', 'findValue(java.lang.String)', (names + change + ' try { r.findValue("split"); return 0; } '
                                                       'catch (Exception e) { return 1; }')
    for key in ('x', 'y', 'width', 'height'):
        yield 'Bounds', '<init>(int,int,int,int)', f'return new Bounds(1,2,3,4).{key};'
        yield 'Bounds', 'set(int,int,int,int)', f'var b = new Bounds(); b.set(-1,2,33,44); return b.{key};'
    for key in ('vertexShader', 'fragmentShader'):
        yield 'Config', '<init>(java.lang.String,java.lang.String)', f'return new Config("vertex","fragment").{key};'
    res = 'var a = new Resolution(480,800,"hd"); '
    yield 'Resolution', '<init>(int,int,java.lang.String)', res + 'return a.portraitWidth * 10 + a.portraitHeight;'
    for key in ('portraitWidth', 'portraitHeight', 'folder'):
        yield 'Resolution', key, res + f'return a.{key};'
    for flag in ('true', 'false'):
        buf = f'var a = new BufferFormat(5,6,7,8,24,4,2,{flag}); '
        yield 'BufferFormat', '<init>(int,int,int,int,int,int,int,boolean)', buf + 'return a.toString();'
        yield 'BufferFormat', 'toString()', buf + 'return a.toString();'
        for key in ('r', 'g', 'b', 'a', 'depth', 'stencil', 'samples'):
            yield 'BufferFormat', key, buf + f'return a.{key};'
        yield 'BufferFormat', 'coverageSampling', buf + 'return a.coverageSampling ? 1 : 0;'


def cases():
    for i, (key, signature, _) in enumerate(fixtures()):
        yield OWNERS[key], signature, f'assetCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object assetCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)')
            body = re.sub(r'new (?:String\[\]|int\[\]\[\])({[^;]+})', lambda m: m[1].replace('{', '[').replace('}', ']'), body)
            yield f'function assetCase{i}() {{ {body} }}\n'
