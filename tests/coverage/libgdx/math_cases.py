"""Deterministic libGDX float-math behavior, including approximation contracts."""


def cases():
    for field in ['nanoToSec','FLOAT_ROUNDING_ERROR','PI','PI2','HALF_PI','E','radiansToDegrees','radDeg','degreesToRadians','degRad']:
        yield 'MathUtils',field,'MathUtils.'+field
    for method in ['sin','cos','sinDeg','cosDeg','tan','tanDeg','atan','atanDeg','asin','acos','asinDeg','acosDeg']:
        values=[-1,-.75,0,.25,1] if method in ['asin','acos','asinDeg','acosDeg'] else [-180,-1,0,.3,1,90,270]
        for value in values:yield 'MathUtils',f'{method}(float)',f'MathUtils.{method}({value}f)'
    for method in ['atanUnchecked','atanUncheckedDeg']:
        for value in [-100,-1,0,.3,1,100]:yield 'MathUtils',f'{method}(double)',f'MathUtils.{method}({value})'
    for method in ['atan2','atan2Deg','atan2Deg360']:
        for x,y in [(1,1),(-1,1),(1,-1),(-1,-1),(0,1),(0,-1),(0,0),(3,-7)]:
            yield 'MathUtils',f'{method}(float,float)',f'MathUtils.{method}({y},{x})'
    for method in ['nextPowerOfTwo','isPowerOfTwo']:
        for value in [0,1,2,3,17,32,1073741825,-1,-2147483648]:
            yield 'MathUtils',f'{method}(int)',f'MathUtils.{method}({value})'
    for primitive,exprs in [('short',['(short)-4,(short)-2,(short)3','(short)8,(short)-2,(short)3']),('int',['-4,-2,3','1,-2,3','8,-2,3']),('float',['-4.2f,-2,3','.1f,-2,3','8.2f,-2,3']),('double',['-4.2,-2.0,3.0','.1,-2.0,3.0','8.2,-2.0,3.0'])]:
        for args in exprs:yield 'MathUtils',f'clamp({primitive},{primitive},{primitive})',f'MathUtils.clamp({args})'
    # Adjacent integers above 32 bits must remain distinct. Include both
    # signed endpoints of the exact numeric range and reversed bounds.
    for value, lower, upper in [(-9007199254740991, -4294967299, 4294967299),
                                (-4294967298, -4294967299, 4294967299),
                                (4294967298, -4294967299, 4294967299),
                                (9007199254740991, -4294967299, 4294967299),
                                (9007199254740991, 0, 9007199254740991),
                                (-9007199254740991, -9007199254740991, 0),
                                (0, 4294967299, -4294967299)]:
        yield 'MathUtils', 'clamp(long,long,long)', f'MathUtils.clamp({value}L,{lower}L,{upper}L)'
    for method in ['lerp','norm','lerpAngle','lerpAngleDeg']:
        for args in ['2,8,0.25f','8,-2,0.5f','350,10,0.5f','-5,6,1.2f']:
            yield 'MathUtils',f'{method}(float,float,float)',f'MathUtils.{method}({args})'
    for args in ['0,10,20,40,5','3,-7,8,-6,1','-2,2,-10,10,3']:
        yield 'MathUtils','map(float,float,float,float,float)',f'MathUtils.map({args})'
    for method in ['floor','ceil','round','floorPositive','ceilPositive','roundPositive']:
        for value in [-16384,-2.75,-2.5,-2.25,0,.25,.5,2.75,16384]:
            yield 'MathUtils',f'{method}(float)',f'MathUtils.{method}({value}f)'
    for value in [0,.0000005,.1,-1]:
        yield 'MathUtils','isZero(float)',f'MathUtils.isZero({value}f)'
        yield 'MathUtils','isZero(float,float)',f'MathUtils.isZero({value}f,0.2f)'
    for args in ['1,1','1,1.0000005f','1,1.1f','1,2']:
        yield 'MathUtils','isEqual(float,float)',f'MathUtils.isEqual({args})'
        yield 'MathUtils','isEqual(float,float,float)',f'MathUtils.isEqual({args},0.2f)'
    for value in [.1,1,2,8,100]:
        yield 'MathUtils','log(float,float)',f'MathUtils.log(3,{value}f)'
        yield 'MathUtils','log2(float)',f'MathUtils.log2({value}f)'
