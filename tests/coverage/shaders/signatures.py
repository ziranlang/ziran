"""Representative calls, independent of the graphics implementation."""


def arguments(gl):
    calls = {}
    def group(names, args, prefix='', stage='compute'):
        for name in names.split():
            calls[name] = (args, prefix, stage)

    vec = 'vec3(0.5)' if gl else 'vec3f(0.5)'
    pair = vec + ',' + vec
    group('all any', 'bvec2(true)' if gl else 'vec2<bool>(true)')
    group('clamp fma mix smoothstep', '0.1,0.5,0.9' if gl else '0.1f,0.5f,0.9f')
    group('max min pow step', '0.2,0.5')
    group('cross distance dot reflect outerProduct', pair)
    group('refract', pair + ',0.5')
    group('faceforward faceForward', pair + ',' + vec)
    group('length normalize', vec)
    group('determinant inverse transpose matrixCompMult', 'mat2(1.)' if gl else 'mat2x2f(vec2f(1.),vec2f(2.))')
    group('ldexp', '0.5,1')
    group('acosh', '1.5')
    group('fwidth fwidthCoarse fwidthFine dFdx dFdxCoarse dFdxFine dFdy dFdyCoarse dFdyFine '
          'dpdx dpdxCoarse dpdxFine dpdy dpdyCoarse dpdyFine', '0.5', '', 'fragment')
    if gl:
        group('matrixCompMult', 'mat2(1.),mat2(1.)')
        group('mod', '0.5,0.3')
        group('modf', '0.5,x', 'float x;')
        group('frexp', '0.5,x', 'int x;')
        group('allInvocations anyInvocation allInvocationsEqual', 'true', '', 'fragment')
        group('barrier memoryBarrier memoryBarrierBuffer memoryBarrierImage memoryBarrierAtomicCounter '
              'memoryBarrierShared groupMemoryBarrier', '')
        group('EmitVertex EndPrimitive', '', '', 'geometry')
        group('EmitStreamVertex EndStreamPrimitive', '0', '', 'geometry')
        group('ftransform', '', '', 'vertex')
        group('equal notEqual lessThan lessThanEqual greaterThan greaterThanEqual', pair)
        group('intBitsToFloat', '1')
        group('uintBitsToFloat bitCount bitfieldReverse findLSB findMSB unpackHalf2x16 unpackSnorm2x16 '
              'unpackSnorm4x8 unpackUnorm2x16 unpackUnorm4x8', '1u')
        group('bitfieldExtract', '1u,0,1')
        group('bitfieldInsert', '1u,1u,0,1')
        group('unpackDouble2x32', 'double(0.5)')
        group('packDouble2x32', 'uvec2(1u)')
        group('packHalf2x16 packSnorm2x16 packUnorm2x16', 'vec2(0.5)')
        group('packSnorm4x8 packUnorm4x8', 'vec4(0.5)')
        group('uaddCarry usubBorrow', '1u,1u,c', 'uint c;')
        group('umulExtended', '1u,1u,a,b', 'uint a,b;')
        group('imulExtended', '1,1,a,b', 'int a,b;')
        group('interpolateAtCentroid', 'a', 'in float a;', 'fragment')
        group('interpolateAtSample', 'a,0', 'in float a;', 'fragment')
        group('interpolateAtOffset', 'a,vec2(0.)', 'in float a;', 'fragment')
        group('subpassLoad', 's', 'layout(input_attachment_index=0,binding=0) uniform subpassInput s;', 'fragment')
        for suffix in 'Add Min Max And Or Xor Exchange CompSwap'.split():
            arg = ',1u,2u' if suffix == 'CompSwap' else ',1u'
            group('atomic' + suffix, 'a' + arg, 'shared uint a;')
            group('atomicCounter' + suffix, 'a' + arg, 'layout(binding=0) uniform atomic_uint a;')
            group('imageAtomic' + suffix, 'a,ivec2(0)' + arg, 'layout(r32ui) uniform uimage2D a;')
        group('atomicCounterSubtract', 'a,1u', 'layout(binding=0) uniform atomic_uint a;')
        group('atomicCounter atomicCounterIncrement atomicCounterDecrement', 'a', 'layout(binding=0) uniform atomic_uint a;')
        group('imageLoad', 'a,ivec2(0)', 'layout(rgba32f) uniform image2D a;')
        group('imageStore', 'a,ivec2(0),vec4(1.)', 'layout(rgba32f) uniform image2D a;')
        group('imageSize', 'a', 'layout(rgba32f) uniform image2D a;')
        group('imageSamples', 'a', 'layout(rgba32f) uniform image2DMS a;')
        group('textureSamples', 's', 'uniform sampler2DMS s;')
        group('textureSize', 's,0', 'uniform sampler2D s;')
        group('textureQueryLevels', 's', 'uniform sampler2D s;')
        group('texelFetch', 's,ivec2(0),0', 'uniform sampler2D s;')
        group('texelFetchOffset', 's,ivec2(0),0,ivec2(0)', 'uniform sampler2D s;')
        for kind in ('', 'Proj', 'Gather', 'Query'):
            for mode in ('', 'Grad', 'Lod'):
                for offset in ('', 'Offset', 'Offsets'):
                    name = 'texture' + kind + mode + offset
                    arg = 's,vec3(1.)' if kind == 'Proj' else 's,vec2(0.)'
                    if mode == 'Grad':
                        arg += ',vec2(0.),vec2(0.)'
                    if mode == 'Lod' and kind != 'Query':
                        arg += ',0.'
                    if offset:
                        arg += ',ivec2(0)' if offset == 'Offset' else ',ivec2[4](ivec2(0),ivec2(0),ivec2(0),ivec2(0))'
                    group(name, arg, 'uniform sampler2D s;', 'fragment')
        for kind in ('1D', '2D', '3D', 'Cube'):
            for base in ('texture', 'shadow'):
                for end in ('', 'Proj', 'Lod', 'ProjLod'):
                    dim = 3 if kind == 'Cube' or base == 'shadow' else int(kind[0])
                    dim += int('Proj' in end)
                    coord = '1.' if dim == 1 else f'vec{dim}(1.)'
                    group(base + kind + end, 's,' + coord + (',0.' if 'Lod' in end else ''),
                          'uniform sampler' + kind + ('Shadow' if base == 'shadow' else '') + ' s;', 'fragment')
    else:
        group('atan2', '0.5,1.')
        group('select', '1,2,true')
        group('arrayLength', '&a', '@group(0) @binding(0) var<storage,read> a:array<u32>;')
        group('atomicLoad', '&a', 'var<workgroup> a:atomic<u32>;')
        group('atomicStore atomicExchange', '&a,1u', 'var<workgroup> a:atomic<u32>;')
        group('atomicCompareExchangeWeak', '&a,1u,2u', 'var<workgroup> a:atomic<u32>;')
        group('workgroupUniformLoad', '&a', 'var<workgroup> a:u32;')
        group('storageBarrier textureBarrier workgroupBarrier subgroupElect', '')
        group('subgroupBallot subgroupAll subgroupAny', 'true')
        group('quadBroadcast subgroupBroadcast subgroupShuffle', '1u,0u')
        group('subgroupAdd subgroupAnd subgroupMax subgroupMin subgroupMul subgroupOr subgroupXor '
              'quadSwapDiagonal quadSwapX quadSwapY', '1u')
        group('countLeadingZeros countOneBits countTrailingZeros firstLeadingBit firstTrailingBit reverseBits '
              'unpack2x16float unpack2x16snorm unpack2x16unorm unpack4x8snorm unpack4x8unorm unpack4xI8 unpack4xU8', '1u')
        group('extractBits', '1u,0u,1u')
        group('insertBits', '1u,1u,0u,1u')
        group('dot4I8Packed dot4U8Packed', '1u,1u')
        group('pack2x16float pack2x16snorm pack2x16unorm', 'vec2f(0.5)')
        group('pack4x8snorm pack4x8unorm', 'vec4f(0.5)')
        group('pack4xI8 pack4xI8Clamp', 'vec4i(1)')
        group('pack4xU8 pack4xU8Clamp', 'vec4u(1u)')
        tex = '@group(0) @binding(0) var t:texture_2d<f32>;'
        sample = tex + '@group(0) @binding(1) var s:sampler;'
        depth = '@group(0) @binding(0) var t:texture_depth_2d;@group(0) @binding(1) var s:sampler_comparison;'
        group('textureDimensions textureNumLevels', 't', tex)
        group('textureNumSamples', 't', tex.replace('texture_2d', 'texture_multisampled_2d'))
        group('textureNumLayers', 't', tex.replace('texture_2d', 'texture_2d_array'))
        group('textureLoad', 't,vec2i(0),0', tex)
        group('textureStore', 't,vec2i(0),vec4f(1.)', '@group(0) @binding(0) var t:texture_storage_2d<rgba8unorm,write>;')
        group('textureSample', 't,s,vec2f(0.)', sample, 'fragment')
        group('textureSampleGrad', 't,s,vec2f(0.),vec2f(0.),vec2f(0.)', sample, 'fragment')
        group('textureSampleLevel textureSampleBias', 't,s,vec2f(0.),0.', sample, 'fragment')
        group('textureGather', '0,t,s,vec2f(0.)', sample, 'fragment')
        group('textureSampleCompare textureSampleCompareLevel textureGatherCompare', 't,s,vec2f(0.),0.', depth, 'fragment')
        group('textureSampleBaseClampToEdge', 't,s,vec2f(0.)', sample.replace('texture_2d<f32>', 'texture_external'), 'fragment')
        raw = 'requires buffer_view;@group(0) @binding(0) var<storage,read> a:buffer;'
        group('bufferLength', '&a', raw)
        group('bufferView', '&a,0u', raw)
        group('bufferArrayView', '&a,0u,4u', raw)
    return calls
