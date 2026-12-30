"""Compare raw IEEE-754 words and libGDX's lossy ABGR alpha encoding."""
OWNER = 'com.badlogic.gdx.utils.NumberUtils'


def fixtures():
    yield '<init>()', 'return new NumberUtils()!=new NumberUtils();'
    for value in ['0.0f','-0.0f','1.25f','-9.5f','1.0e-30f','3.4e38f']:
        for method in ['floatToIntBits','floatToRawIntBits','floatToIntColor']:
            yield method+'(float)',f'return NumberUtils.{method}({value});'
    for value, word in [('0.0','0'), ('1.0','4607182418800017408'), ('-2.5','-4610560118520545280'), ('1.25','4608308318706860032')]:
        word = str(int(word) // (1 << 32)) + '*4294967296'
        yield 'doubleToLongBits(double)', f'return NumberUtils.doubleToLongBits({value})=={word}L;'
        yield 'longBitsToDouble(long)', f'return NumberUtils.longBitsToDouble({word}L)=={value};'
    for word in (1, 256, 65537, 2147483647):
        yield 'longBitsToDouble(long)', f'return NumberUtils.doubleToLongBits(NumberUtils.longBitsToDouble({word}));'
    for word in [0,1,1065353216,1073741824,-1082130432,0x7f7fffff,-1,-16777216,0x12345678]:
        yield 'intBitsToFloat(int)',f'return NumberUtils.floatToIntBits(NumberUtils.intBitsToFloat({word}));'
        yield 'intToFloatColor(int)',f'return NumberUtils.floatToRawIntBits(NumberUtils.intToFloatColor({word}));'
        yield 'floatToIntColor(float)',f'return NumberUtils.floatToIntColor(NumberUtils.intToFloatColor({word}));'


def type_checks():
    yield OWNER,'@type','numberUtilsIdentity()'


def cases():
    yield from type_checks()
    for i,(method,_) in enumerate(fixtures()):
        yield OWNER,method,f'numberUtilsCase{i}()'


def helpers(language):
    if language=='java':
        yield 'static Object numberUtilsIdentity() { Object obj=new NumberUtils(); Object other=new Color(); return obj instanceof NumberUtils && !(other instanceof NumberUtils) && (NumberUtils)obj==obj; }\n'
    else:
        yield 'function numberUtilsIdentity() { const obj:unknown=new NumberUtils(); const other=new Color(); return ClassReflection.isInstance(NumberUtils,obj) && !ClassReflection.isInstance(NumberUtils,other) && (obj as NumberUtils)==obj; }\n'
    for i,(_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object numberUtilsCase{i}() {{ {body} }}\n'
        else:
            body=body.replace('f)',')').replace('L;', ';').replace('L)', ')')
            yield f'function numberUtilsCase{i}() {{ {body} }}\n'
