"""Camera transforms, projection, and deferred frustum updates against libGDX."""
G = 'com.badlogic.gdx.graphics.'
M = 'com.badlogic.gdx.math.'
OWNER, ORTHO, PERSP = (G+n for n in ('Camera', 'OrthographicCamera', 'PerspectiveCamera'))
V2, V3, MATRIX, QUAT = (M+n for n in ('Vector2','Vector3','Matrix4','Quaternion'))
IMPORTS = [(n,'vector3.c') for n in (OWNER, ORTHO, PERSP, V3)]
IMPORTS += [(V2,'gdx.c'), (MATRIX,'math.c'), (QUAT,'math.c')]


def fixtures():
    for kind, args, types, field in [(ORTHO, '80,40', 'float,float', 'zoom'),
                                     (PERSP, '60,80,40', 'float,float,float', 'fieldOfView')]:
        name = kind.split('.')[-1]
        new = f'new {name}({args})'
        start = f'var c = {new}; '
        base = f'Camera c = {new}; '
        for sig, actual in [('', ''), (types, args)]:
            for prop in ('near','far','viewportWidth','viewportHeight','projection.val[0]','view.val[14]',field):
                yield kind, f'<init>({sig})', f'return new {name}({actual}).{prop};'
        yield kind, field, start+f'c.{field} = 2; c.update(); return c.projection.val[0];'
        for prop in ('position.x','direction.z','up.y','combined.val[5]','view.val[10]','projection.val[14]',
                     'invProjectionView.val[0]','near','far','viewportWidth','viewportHeight','frustum.planePoints[0].x'):
            yield OWNER, prop.split('.')[0], base+f'return c.{prop};'
        for order in ('','true','false'):
            method = 'update(boolean)' if order else 'update()'
            for owner, setup in [(kind,start),(OWNER,base)]:
                for expr in ('c.combined.val[12]','c.view.val[14]','c.invProjectionView.val[12]',
                             'c.frustum.planePoints[0].x','c.frustum.pointInFrustum(0,0,-1)'):
                    yield owner, method, setup+f'c.position.set(50,7,4); c.update({order}); return {expr};'
        for v in ('0,0,-5','3,-1,-8'):
            for expr in ('p.x','p.y','p.z','p == a ? 1 : 0'):
                yield OWNER, 'project('+V3+',float,float,float,float)', base+f'var a = new Vector3({v}); var p = c.project(a,2,4,200,80); return {expr};'
    start = 'var c = new OrthographicCamera(); '
    for down in ('true','false'):
        for prop in ('position.x','position.y','direction.z','up.y','combined.val[5]','viewportWidth','viewportHeight'):
            yield ORTHO,'setToOrtho(boolean,float,float)',start+f'c.zoom = 2; c.setToOrtho({down},40,60); return c.{prop};'
    for sig, call in [('rotate(float)','rotate(90)'),('translate(float,float)','translate(2,-3)'),
                      ('translate('+V2+')','translate(new Vector2(4,5))')]:
        for prop in ('up.x','up.y','position.x','position.y'):
            yield ORTHO,sig,start+f'c.{call}; return c.{prop};'
    base = 'Camera c = new PerspectiveCamera(); '
    for sig, call in [('lookAt(float,float,float)','lookAt(3,4,-5)'),
                      ('lookAt('+V3+')','lookAt(new Vector3(0,1,0))'),
                      ('lookAt('+V3+')','lookAt(new Vector3(0,-1,0))'),
                      ('lookAt('+V3+')','lookAt(new Vector3())'),
                      ('normalizeUp()','up.set(1,2,3); c.normalizeUp()'),
                      ('rotate(float,float,float,float)','rotate(90,1,0,0)'),
                      ('rotate('+V3+',float)','rotate(new Vector3(0,1,0),90)'),
                      ('rotate('+MATRIX+')','rotate(new Matrix4().setToRotation(0,0,1,90))'),
                      ('rotate('+QUAT+')','rotate(new Quaternion().setFromAxis(1,0,0,90))'),
                      ('rotateAround('+V3+','+V3+',float)','rotateAround(new Vector3(3,4,0),new Vector3(0,0,1),90)'),
                      ('transform('+MATRIX+')','transform(new Matrix4().setToTranslation(1,2,3))'),
                      ('translate(float,float,float)','translate(4,5,6)'),
                      ('translate('+V3+')','translate(new Vector3(1,2,3))')]:
        for attr in ('position','up','direction'):
            for key in 'xyz':
                yield OWNER, sig, base+f'c.{call}; return c.{attr}.{key};'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'cameraCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object cameraCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('Camera c = ', 'const c: Camera = ').replace('var ', 'const ')
            yield f'function cameraCase{i}() {{ {body} }}\n'
