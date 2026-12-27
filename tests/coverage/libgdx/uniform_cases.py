"""Managed input descriptors and material/environment mask selection."""
G = 'com.badlogic.gdx.graphics.g3d.'
BASE = G+'shaders.BaseShader'
UNIFORM = BASE+'$Uniform'
VALIDATOR = BASE+'$Validator'
INPUTS = G+'shaders.DefaultShader$Inputs'
RENDERABLE = G+'Renderable'
VALIDATE = f'validate({BASE},int,{RENDERABLE})'
IMPORTS = [(name.replace('$','.'),'records.c') for name in (UNIFORM, VALIDATOR, INPUTS,
           RENDERABLE, G+'Material', G+'Environment', G+'attributes.FloatAttribute', G+'attributes.ColorAttribute')]
IMPORTS.append(('com.badlogic.gdx.utils.reflect.ClassReflection','contracts.c'))
FIELDS = (
    'projTrans',
    'viewTrans',
    'projViewTrans',
    'cameraPosition',
    'cameraDirection',
    'cameraUp',
    'cameraNearFar',
    'worldTrans',
    'viewWorldTrans',
    'projViewWorldTrans',
    'normalMatrix',
    'bones',
    'shininess',
    'opacity',
    'diffuseColor',
    'diffuseTexture',
    'diffuseUVTransform',
    'specularColor',
    'specularTexture',
    'specularUVTransform',
    'emissiveColor',
    'emissiveTexture',
    'emissiveUVTransform',
    'reflectionColor',
    'reflectionTexture',
    'reflectionUVTransform',
    'normalTexture',
    'normalUVTransform',
    'ambientTexture',
    'ambientUVTransform',
    'alphaTest',
    'ambientCube',
    'dirLights',
    'pointLights',
    'spotLights',
    'environmentCubemap',
)


def fixtures():
    for args, sig in [('', ''), (',24', ',long'), (',4,9', ',long,long'), (',1,2,3', ',long,long,long')]:
        setup=f'var u=new Uniform("u_test"{args}); '
        yield UNIFORM, f'<init>(java.lang.String{sig})', setup+'return u.alias+"/"+u.materialMask+"/"+u.environmentMask+"/"+u.overallMask;'
        for field in ('alias','materialMask','environmentMask','overallMask'):
            yield UNIFORM,field,setup+'return u.'+field+';'
    yield UNIFORM,'alias','return new Uniform(null).alias==null;'
    yield INPUTS,'<init>()','var a=new Inputs(); var b=new Inputs(); return a!=b;'
    for field in FIELDS:
        # Compare the descriptor and its association with a registered attribute.
        setup=f'var u=Inputs.{field}; '
        for value in ('u.alias', 'u.materialMask', 'u.environmentMask', 'u.overallMask',
                      f'u==Inputs.{field}', 'u.validate(null,1,null)'):
            yield INPUTS,field,setup+'return '+value+';'
    m='ColorAttribute.Diffuse'
    e='FloatAttribute.Shininess'
    for arg in ['',m,e,m+','+e,e+','+m,'0,0,'+m+'|'+e,m+','+e+','+m+'|'+e,'4294967296L']:
        decl='var u=new Uniform("u_scene"'+(','+arg if arg else '')+'); '
        for slots in (-1,0,1,2,3):
            body=decl
            if slots>=0:
                body+='var r=new Renderable(); '
                if slots&1:
                    body+='var mat=new Material(); mat.set(ColorAttribute.createDiffuse(1,0,0,1)); r.material=mat; '
                if slots&2:
                    body+='var env=new Environment(); env.set(FloatAttribute.createShininess(2)); r.environment=env; '
            target='null' if slots<0 else 'r'
            yield UNIFORM,VALIDATE,body+f'return u.validate(null,7,{target});'
            yield VALIDATOR,VALIDATE,body+f'Validator rule=u; return rule.validate(null,-1,{target});'
    for name in ('diffuseColor','specularColor','shininess','cameraUp'):
        for where in ('material','environment'):
            cls='Material' if where=='material' else 'Environment'
            setup='var r=new Renderable(); var set=new '+cls+'(); set.set(ColorAttribute.createDiffuse(1,0,1,1)); r.'+where+'=set; '
            yield INPUTS,name,setup+f'return Inputs.{name}.validate(null,0,r);'


def type_checks():
    for name in (UNIFORM,VALIDATOR,INPUTS):
        yield name,'@type','shaderType'+name.split('$')[-1]+'()'


def cases():
    yield from type_checks()
    for i,(owner,key,_) in enumerate(fixtures()):
        yield owner,key,f'uniformCase{i}()'


def helpers(language):
    for owner,_,expr in type_checks():
        name=owner.split('$')[-1]
        make='new Inputs()' if owner==INPUTS else 'new Uniform("u_diffuseColor",ColorAttribute.Diffuse)'
        if language=='java':
            begin=f'static Object {expr} {{ Object a={make}; Object other=new Material(); if(!(a instanceof {name}) || other instanceof {name}) return -1; {name} v=({name})a; '
        else:
            begin=f'function {expr} {{ const a:unknown={make}; const other=new Material(); if(!ClassReflection.isInstance({name},a) || ClassReflection.isInstance({name},other)) return -1; const v=a as {name}; '
        if owner==INPUTS:
            yield begin+'return v==a && v!=new Inputs();}\n'
        else:
            yield begin+('var' if language=='java' else 'const')+' r=new Renderable(); if(v.validate(null,3,r))return -2; r.material=new Material(ColorAttribute.createDiffuse(1,0,0,1)); return v.validate(null,3,r); }\n'
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object uniformCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('var ','const ').replace('Validator rule=', 'const rule:Validator=').replace('4294967296L','4294967296')
            yield f'function uniformCase{i}() {{ {body} }}\n'
