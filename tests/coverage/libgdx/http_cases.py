"""Request metadata, body ownership, builder lifetimes and reset semantics."""
G = 'com.badlogic.gdx.'
REQ = G+'Net$HttpRequest'
BUILDER = G+'net.HttpRequestBuilder'
IMPORTS = [(REQ.replace('$','.'),'records.c'), (BUILDER,'records.c')]
S = 'java.lang.String'
NEW = 'var r = new HttpRequest(); '
BUILD = 'var b = new HttpRequestBuilder(); '
FIELDS = [('Method','String','"PATCH"'),('Url','String','"https://libgdx.com/"'),
          ('Content','String','"data=β"'),('TimeOut','int','251'),('FollowRedirects','boolean','true'),
          ('IncludeCredentials','boolean','true')]
FILLED = ''.join(f'r.set{name}({arg}); ' for name, _, arg in FIELDS)+'r.setHeader("Accept","text/plain"); '


def fixtures():
    for name,kind,arg in FIELDS:
        expr = f'r.get{name}()'
        getter, setter = 'get'+name+'()',f'set{name}({S if kind == "String" else kind})'
        yield REQ, '<init>()', NEW+'return '+expr+';'
        yield REQ, setter, NEW+f'r.set{name}({arg}); return {expr};'
        yield REQ, getter, NEW+FILLED+f'return {expr};'
        yield REQ, 'reset()', NEW+FILLED+f'r.reset(); return {expr};'
    yield REQ, '<init>('+S+')', 'return new HttpRequest("GET").getMethod();'
    headers = 'r.setHeader("Accept","one"); r.setHeader("Accept","two"); r.setHeader("accept","case"); '
    for expr in ('r.getHeaders().get("Accept")','r.getHeaders().get("accept")','r.getHeaders().size()'):
        yield REQ, f'setHeader({S},{S})', NEW+headers+f'return {expr};'
    yield REQ, 'getHeaders()', NEW+'var h = r.getHeaders(); h.put("X-Test","three"); return r.getHeaders().get("X-Test");'
    yield REQ, 'reset()', NEW+headers+'var h = r.getHeaders(); r.reset(); return h.size();'
    stream = 'var stream = new java.io.ByteArrayInputStream(new byte[]{1,2,3}); '
    for method in ('setContent(java.io.InputStream,long)', 'getContentStream()'):
        yield REQ,method,NEW+stream+'r.setContent(stream,3); return r.getContentStream()==stream ? 1 : 0;'
    yield BUILDER,'content(java.io.InputStream,long)',BUILD+stream+'return b.newRequest().content(stream,3).build().getContentStream()==stream ? 1 : 0;'
    yield REQ,'reset()',NEW+stream+'r.setContent(stream,3); r.reset(); return r.getContentStream()==null ? 1 : 0;'
    for app in ('t.noApp()', 't.type(true)', 't.type(false)'):
        yield REQ,'setFollowRedirects(boolean)','var t=new ToolTrace(); '+NEW+app+'; var kind="set"; try { r.setFollowRedirects(false); } catch(Exception e) { kind=ToolTrace.kind(e); } t.end(); return kind+r.getFollowRedirects();'
    for method, expr in [('getContentStream()', 'r.getContentStream() == null ? 1 : 0'),('getContentLength()', 'r.getContentLength()')]:
        yield REQ, method, NEW+f'return {expr};'
        yield REQ, method, NEW+'r.setContent(null,150); '+f'return {expr};'
    for expr in ('r.getContentLength()', 'r.getContent()'):
        yield REQ,'setContent(java.io.InputStream,long)',NEW+'r.setContent("text"); r.setContent(null,123); return '+expr+';'
    yield REQ, 'reset()', NEW+'r.setContent(null,123); r.reset(); return r.getContentLength();'
    yield BUILDER, '<init>()', BUILD+'return b.newRequest().build().getTimeOut();'
    yield BUILDER, 'newRequest()', BUILD+'return b.newRequest() == b ? 1 : 0;'
    yield BUILDER, 'build()', BUILD+'var a = b.newRequest().method("GET").build(); var d = b.newRequest().build(); return a == d ? 1 : 0;'
    yield BUILDER, 'build()', BUILD+'var a = b.newRequest().method("GET").build(); return b.newRequest().build().getMethod();'
    for name, kind, arg in FIELDS:
        method = {'TimeOut':'timeout','Url':'url'}.get(name,name[0].lower()+name[1:])
        sig = f'{method}({S if kind == "String" else kind})'
        for expr in ('a == b ? 1 : 0',f'a.build().get{name}()'):
            yield BUILDER,sig,BUILD+f'var a = b.newRequest().{method}({arg}); return {expr};'
    yield BUILDER,'content(java.io.InputStream,long)',BUILD+'return b.newRequest().content(null,987).build().getContentLength();'
    yield BUILDER,f'header({S},{S})',BUILD+'return b.newRequest().header("Accept","text/plain").build().getHeaders().get("Accept");'
    for field, value, operation in [('baseUrl','"https://libgdx.com/"','url("news").build().getUrl()'),
                                    ('defaultTimeout','120','build().getTimeOut()')]:
        yield BUILDER,field,BUILD+f'var old = HttpRequestBuilder.{field}; HttpRequestBuilder.{field} = {value}; var result = b.newRequest().{operation}; HttpRequestBuilder.{field} = old; return result;'
    for sig, call in [('build()', 'b.build()'),('newRequest()', 'b.newRequest().newRequest()')]:
        yield BUILDER,sig,BUILD+f'try {{ {call}; }} catch (RuntimeException error) {{ return error.getMessage(); }} return "accepted";'


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner, method, f'httpCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object httpCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('new java.io.ByteArrayInputStream(new byte[]{1,2,3})','new Uint8Array([1,2,3])').replace('catch (NullPointerException error)','catch (error)')
            body = body.replace('var kind', 'let kind').replace('var ', 'const ').replace('catch(Exception e)', 'catch(e)').replace('catch (RuntimeException error)', 'catch (error)').replace('error.getMessage()', '(error as Error).message')
            yield f'function httpCase{i}() {{ {body} }}\n'
