"""Vertex layout byte packing, lookup, ordering and pooled read-only cursors."""
OWNER = 'com.badlogic.gdx.graphics.VertexAttributes'
ATTRIBUTE = 'com.badlogic.gdx.graphics.VertexAttribute'
IMPORTS = [(OWNER, 'records.c'), (ATTRIBUTE, 'records.c'),
           ('com.badlogic.gdx.utils.Collections', 'collections.c')]
POSITION = 'VertexAttribute.Position()'
TEXTURE = 'VertexAttribute.TexCoords(3)'
CTOR = f'<init>({ATTRIBUTE}[])'


def observations():
    yield CTOR, 'try { new VertexAttributes(); } catch (Exception e) { return e.getMessage(); } return "accepted";'
    for attributes in ((POSITION,), (POSITION, 'VertexAttribute.ColorPacked()', TEXTURE),
                       ('new VertexAttribute(32,3,5120,false,"byte")', POSITION, 'VertexAttribute.Normal()'),
                       (TEXTURE, 'VertexAttribute.TexCoords(1)', 'VertexAttribute.BoneWeight(2)', 'VertexAttribute.BoneWeight(5)'),
                       ('new VertexAttribute(128,3,"hash😀")', 'VertexAttribute.Binormal()', 'VertexAttribute.ColorUnpacked()')):
        args = ','.join(attributes)
        init = f'var a=new VertexAttributes({args}); '
        yield CTOR, init+'return a.vertexSize;'
        for field in ('vertexSize', 'size()', 'getMask()', 'getMaskWithSizePacked()', 'getBoneWeights()', 'getTextureCoordinates()', 'hashCode()'):
            yield field, init+f'return a.{field};'
        for i in range(len(attributes)):
            yield 'get(int)', init+f'return a.get({i}).offset;'
            yield 'iterator()', init+'var it=a.iterator(); '+'it.next(); '*i+'return it.next().alias;'
        yield 'iterator()', init+'var it=a.iterator(); '+'it.next(); '*len(attributes)+'return it.hasNext();'
        for usage in (1, 8, 16, 64):
            yield 'findByUsage(int)', init+f'var field=a.findByUsage({usage}); return field==null ? "absent" : field.alias;'
            yield 'getOffset(int)', init+f'return a.getOffset({usage});'
            yield 'getOffset(int,int)', init+f'return a.getOffset({usage},-25);'
        yield 'equals(java.lang.Object)', init+f'return a.equals(new VertexAttributes({args}));'
        yield 'equals(java.lang.Object)', init+'return a.equals(null);'
        yield 'equals(java.lang.Object)', init+'return a.equals(a);'
        yield 'hashCode()', init+'a.get(0).alias="changed"; return a.hashCode();'
    init = f'var a=new VertexAttributes({POSITION},{TEXTURE}); '
    for other in (POSITION, POSITION+','+TEXTURE, TEXTURE+','+POSITION, POSITION+',VertexAttribute.Normal()',
                  POSITION+',VertexAttribute.TexCoords(2)', POSITION+',new VertexAttribute(16,3,"uv",3)',
                  POSITION+',new VertexAttribute(16,2,5126,true,"uv",3)', POSITION+',new VertexAttribute(16,2,5123,false,"uv",3)',
                  POSITION+',new VertexAttribute(16,2,"different",3)'):
        pair = init+f'var b=new VertexAttributes({other}); '
        yield f'compareTo({OWNER})', pair+'return a.compareTo(b);'
        yield f'compareTo({OWNER})', pair+'return b.compareTo(a);'
        yield 'equals(java.lang.Object)', pair+'return a.equals(b);'
    yield 'toString()', init+'String text=a.toString(); return text.equals("[(a_position, 1, 3, 0)\\n(a_texCoord3, 16, 2, 12)\\n]");'
    yield 'getTextureCoordinates()', init+'a.get(1).unit=7; return a.getTextureCoordinates();'
    yield 'getTextureCoordinates()', init+'a.getTextureCoordinates(); a.get(1).unit=7; return a.getTextureCoordinates();'
    yield 'getBoneWeights()', 'var a=new VertexAttributes(VertexAttribute.BoneWeight(4)); a.getBoneWeights(); a.get(0).unit=2; return a.getBoneWeights();'
    yield CTOR, 'var p=VertexAttribute.Position(); var b=new VertexAttributes(VertexAttribute.Normal(),p); return p.offset;'
    yield CTOR, 'var p=VertexAttribute.Position(); var entries=new VertexAttribute[]{p}; var a=new VertexAttributes(entries); entries[0]=VertexAttribute.Normal(); return a.get(0)==p;'
    yield 'iterator()', init+'var first=a.iterator(); a.iterator(); return first==a.iterator();'
    yield 'iterator()', init+'Collections.allocateIterators=true; var first=a.iterator(); a.iterator(); var second=a.iterator(); Collections.allocateIterators=false; return first==second;'
    for before, action in (('', 'it.remove()'), ('it.next(); it.next(); ', 'it.next()'),
                           ('a.iterator(); ', 'it.hasNext()'), ('a.iterator(); ', 'it.next()')):
        yield 'iterator()', init+'var it=a.iterator(); '+before+'try { '+action+'; } catch (Exception e) { return e.getMessage(); } return "accepted";'


def fixtures():
    for method, body in observations():
        yield OWNER, method, body


def cases():
    for i, (method, _) in enumerate(observations()):
        yield OWNER, method, f'vertexLayoutCase{i}()'


def helpers(language):
    for i, (_, body) in enumerate(observations()):
        if language == 'java':
            yield f'static Object vertexLayoutCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('var ', 'const ').replace('catch (Exception e)', 'catch (e)').replace('e.getMessage()', '(e as Error).message')
            body = body.replace('new VertexAttribute[]{p}', '[p]').replace('String text=', 'const text=').replace('text.equals(', 'text===(')
            yield f'function vertexLayoutCase{i}() {{ {body} }}\n'
