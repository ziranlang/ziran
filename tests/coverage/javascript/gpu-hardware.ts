import type { secureBrowser } from "./secure-browser.ts";

// Observe the actual WebIDL conversion twice. A throwing getter must interrupt
// the operation with the same exception. A fresh descriptor must then succeed
// without a GPU validation error. Only accept a hardware adapter.
const adapter = `const adapter=await window.navigator.gpu.requestAdapter();
if(!adapter||adapter.info.isFallbackAdapter)throw Error('Hardware WebGPU adapter required');`;
const device = `const device=await adapter.requestDevice();try{device.pushErrorScope('validation');`;
const done = `const error=await device.popErrorScope();if(error)throw Error(error.message);print(reads,interrupted,error===null);}finally{device.destroy();}`;
const texture = `const texture=device.createTexture({size:[8,8,2],mipLevelCount:2,format:'rgba8unorm',usage:Reflect.get(window,"GPUTextureUsage").RENDER_ATTACHMENT|Reflect.get(window,"GPUTextureUsage").COPY_DST|Reflect.get(window,"GPUTextureUsage").COPY_SRC|Reflect.get(window,"GPUTextureUsage").TEXTURE_BINDING});`;
const buffer = `const buffer=device.createBuffer({size:4096,usage:Reflect.get(window,"GPUBufferUsage").UNIFORM|Reflect.get(window,"GPUBufferUsage").COPY_SRC|Reflect.get(window,"GPUBufferUsage").COPY_DST});`;
const encoder = `const encoder=device.createCommandEncoder();`;
const submit = `device.queue.submit([encoder.finish()]);await device.queue.onSubmittedWorkDone();`;
const canvas = `const canvas=window.document.createElement('canvas');canvas.width=8;canvas.height=8;`;

export function gpuHardware({ run }: ReturnType<typeof secureBrowser>) {
  // Insert a typed, observed dictionary at the selected nesting level.
  function check(
    owner: string,
    fields: string,
    setup: string,
    call: string,
    descriptor: string,
    after = "",
    before = device,
    finish = done
  ) {
    for (const key of fields.split(" ")) {
      const body = `const marker=new Error('${owner}.${key}');let reads=0,interrupted=false;
function observe(value:${owner}){const original=value.${key};Object.defineProperty(value,'${key}',{get(){reads++;if(!interrupted)throw marker;return original;}});return value;}
async function invoke(){${call.replace("@", `observe(${descriptor})`)}}
try{await invoke();}catch(e){if(e!==marker)throw e;interrupted=true;}
if(!interrupted||reads!==1)throw Error('Missing ${owner}.${key} conversion');
await invoke();${after}`;
      const program = run(owner + "." + key, adapter + before + setup + body + finish);
      Object.assign(program, { hardwareGPU: true });
    }
  }
  check(
    "GPUDeviceDescriptor",
    "defaultQueue requiredFeatures requiredLimits",
    "",
    `const d=await adapter!.requestDevice(@);print(d.queue.label,d.limits.maxBindGroups>=1);d.destroy();`,
    `{defaultQueue:{label:'primary'},requiredFeatures:[],requiredLimits:{maxBindGroups:1}}`,
    "",
    "",
    `print(reads,interrupted);`
  );
  check(
    "GPUObjectDescriptorBase",
    "label",
    "",
    `const s=device.createSampler(@);print(s.label);`,
    `{label:'sample'}`
  );
  check(
    "GPUBufferDescriptor",
    "mappedAtCreation size usage",
    "",
    `const b=device.createBuffer(@);print(b.size,b.mapState,b.usage);b.unmap();b.destroy();`,
    `{mappedAtCreation:true,size:64,usage:Reflect.get(window,"GPUBufferUsage").COPY_SRC}`
  );
  check(
    "GPUSamplerDescriptor",
    "addressModeU addressModeV addressModeW compare lodMaxClamp lodMinClamp magFilter maxAnisotropy minFilter mipmapFilter",
    "",
    `const s=device.createSampler(@);print(s.label);`,
    `{label:'linear',addressModeU:'repeat',addressModeV:'mirror-repeat',addressModeW:'clamp-to-edge',compare:'less',lodMaxClamp:4,lodMinClamp:1,magFilter:'linear',maxAnisotropy:2,minFilter:'linear',mipmapFilter:'linear'}`
  );
  check(
    "GPUTextureDescriptor",
    "dimension format mipLevelCount sampleCount size usage viewFormats",
    "",
    `const t=device.createTexture(@);print(t.width,t.height,t.format,t.dimension,t.mipLevelCount,t.sampleCount,t.usage);t.destroy();`,
    `{size:[8,4],dimension:'2d',format:'rgba8unorm',mipLevelCount:2,sampleCount:1,usage:Reflect.get(window,"GPUTextureUsage").TEXTURE_BINDING,viewFormats:['rgba8unorm-srgb']}`
  );
  check(
    "GPUExtent3DDict",
    "depthOrArrayLayers height width",
    "",
    `const t=device.createTexture({size:@,format:'rgba8unorm',usage:Reflect.get(window,"GPUTextureUsage").TEXTURE_BINDING});print(t.width,t.height,t.depthOrArrayLayers);t.destroy();`,
    `{width:8,height:4,depthOrArrayLayers:2}`
  );
  check(
    "GPUTextureViewDescriptor",
    "arrayLayerCount aspect baseArrayLayer baseMipLevel dimension format mipLevelCount usage",
    texture,
    `const view=texture.createView(@);print(view.label);`,
    `{label:'layer',arrayLayerCount:1,aspect:'all',baseArrayLayer:1,baseMipLevel:1,dimension:'2d',format:'rgba8unorm',mipLevelCount:1,usage:Reflect.get(window,"GPUTextureUsage").TEXTURE_BINDING}`
  );
  check(
    "GPUQuerySetDescriptor",
    "count type",
    "",
    `const q=device.createQuerySet(@);print(q.type,q.count);q.destroy();`,
    `{type:'occlusion',count:2}`
  );
  const context =
    canvas +
    `const ctx=canvas.getContext('webgpu') as GPUCanvasContext;const format=window.navigator.gpu.getPreferredCanvasFormat();`;
  const configured = `const t=ctx.getCurrentTexture();print(t.width,t.height,t.format===format);ctx.unconfigure();`;
  check(
    "GPUCanvasConfiguration",
    "format toneMapping usage viewFormats",
    context,
    `ctx.configure(@);${configured}`,
    `{device,format,toneMapping:{mode:'standard'},usage:Reflect.get(window,"GPUTextureUsage").RENDER_ATTACHMENT,viewFormats:[]}`
  );
  check(
    "GPUCanvasToneMapping",
    "mode",
    context,
    `ctx.configure({device,format,toneMapping:@});${configured}`,
    `{mode:'standard'}`
  );
  const copy = texture + buffer + encoder;
  check(
    "GPUTexelCopyBufferInfo",
    "buffer",
    copy,
    `encoder.copyBufferToTexture(@,{texture},[4,4]);`,
    `{buffer,bytesPerRow:256}`,
    submit
  );
  check(
    "GPUTexelCopyBufferLayout",
    "bytesPerRow offset rowsPerImage",
    copy,
    `device.queue.writeTexture({texture},new Uint8Array(1024),@,[4,4]);`,
    `{bytesPerRow:16,offset:4,rowsPerImage:4}`,
    submit
  );
  check(
    "GPUTexelCopyTextureInfo",
    "aspect mipLevel origin texture",
    copy,
    `encoder.copyTextureToBuffer(@,{buffer,bytesPerRow:256},[2,2]);`,
    `{texture,mipLevel:1,aspect:'all',origin:[1,1,1]}`,
    submit
  );
  check(
    "GPUOrigin3DDict",
    "x y z",
    copy,
    `encoder.copyTextureToBuffer({texture,origin:@},{buffer,bytesPerRow:256},[2,2]);`,
    `{x:1,y:2,z:1}`,
    submit
  );
  const external =
    canvas + texture + `const ctx=canvas.getContext('2d')!;ctx.fillRect(0,0,8,8);`;
  check(
    "GPUCopyExternalImageSourceInfo",
    "flipY origin source",
    external,
    `device.queue.copyExternalImageToTexture(@,{texture},[2,2]);`,
    `{source:canvas,flipY:true,origin:[1,2]}`
  );
  check(
    "GPUOrigin2DDict",
    "x y",
    external,
    `device.queue.copyExternalImageToTexture({source:canvas,origin:@},{texture},[2,2]);`,
    `{x:2,y:1}`
  );
  check(
    "GPUCopyExternalImageDestInfo",
    "colorSpace premultipliedAlpha",
    external,
    `device.queue.copyExternalImageToTexture({source:canvas},@,[2,2]);`,
    `{texture,colorSpace:'srgb',premultipliedAlpha:true}`
  );
  check(
    "GPUExternalTextureDescriptor",
    "colorSpace source",
    canvas +
      `canvas.getContext('2d');const frame=new window.VideoFrame(canvas,{timestamp:0});`,
    `const t=device.importExternalTexture(@);print(t.label);`,
    `{source:frame,colorSpace:'srgb',label:'frame'}`,
    `frame.close();`
  );
  const entry = `{binding:0,visibility:4,buffer:{type:'uniform'}}`;
  const layout = `const layout=device.createBindGroupLayout({entries:[${entry}]});`;
  const group = layout + buffer;
  const binding = `{buffer,offset:256,size:256}`;
  check(
    "GPUBindGroupDescriptor",
    "entries layout",
    group,
    `const g=device.createBindGroup(@);print(g.label);`,
    `{layout,label:'group',entries:[{binding:0,resource:${binding}}]}`
  );
  check(
    "GPUBindGroupEntry",
    "binding resource",
    group,
    `const g=device.createBindGroup({layout,entries:[@]});print(g instanceof window.GPUBindGroup);`,
    `{binding:0,resource:${binding}}`
  );
  check(
    "GPUBufferBinding",
    "buffer offset size",
    group,
    `const g=device.createBindGroup({layout,entries:[{binding:0,resource:@}]});print(g instanceof window.GPUBindGroup);`,
    binding
  );
  check(
    "GPUPipelineLayoutDescriptor",
    "bindGroupLayouts",
    layout,
    `const p=device.createPipelineLayout(@);print(p.label);`,
    `{label:'layout',bindGroupLayouts:[layout]}`
  );
  check(
    "GPUBindGroupLayoutDescriptor",
    "entries",
    "",
    `const l=device.createBindGroupLayout(@);print(l.label);`,
    `{label:'uniform',entries:[${entry}]}`
  );
  const add = `const l=device.createBindGroupLayout({entries:[@]});print(l instanceof window.GPUBindGroupLayout);`;
  check("GPUBindGroupLayoutEntry", "binding visibility", "", add, entry);
  for (const [key, owner, keys, desc] of [
    [
      "buffer",
      "GPUBufferBindingLayout",
      "hasDynamicOffset minBindingSize type",
      `{type:'uniform',hasDynamicOffset:true,minBindingSize:16}`
    ],
    ["sampler", "GPUSamplerBindingLayout", "type", `{type:'comparison'}`],
    [
      "texture",
      "GPUTextureBindingLayout",
      "multisampled sampleType viewDimension",
      `{multisampled:false,sampleType:'float',viewDimension:'2d'}`
    ],
    [
      "storageTexture",
      "GPUStorageTextureBindingLayout",
      "access format viewDimension",
      `{access:'write-only',format:'rgba8unorm',viewDimension:'2d'}`
    ],
    ["externalTexture", "", "", `{}`]
  ]) {
    check(
      "GPUBindGroupLayoutEntry",
      key,
      "",
      add,
      `{binding:0,visibility:4,${key}:${desc}}`
    );
    if (owner) {
      check(
        owner,
        keys,
        "",
        add.replace("@", `{binding:0,visibility:4,${key}:@}`),
        desc
      );
    }
  }
  const code = `'override n:u32=1u; @compute @workgroup_size(n) fn main() {}'`;
  const shader = `const shader=device.createShaderModule({code:${code}});`;
  const stage = `{module:shader,entryPoint:'main',constants:{n:2}}`;
  const dispatch = `const pass=encoder.beginComputePass();pass.setPipeline(p);pass.dispatchWorkgroups(1);pass.end();${submit}`;
  check(
    "GPUShaderModuleDescriptor",
    "code",
    "",
    `const m=device.createShaderModule(@);print((await m.getCompilationInfo()).messages.length);`,
    `{code:${code}}`
  );
  check(
    "GPUComputePipelineDescriptor",
    "compute",
    shader + encoder,
    `const p=device.createComputePipeline(@);${dispatch}`,
    `{layout:'auto',compute:${stage}}`
  );
  check(
    "GPUProgrammableStage",
    "constants entryPoint module",
    shader + encoder,
    `const p=device.createComputePipeline({layout:'auto',compute:@});${dispatch}`,
    stage
  );
  check(
    "GPUPipelineDescriptorBase",
    "layout",
    shader + encoder,
    `const p=device.createComputePipeline(@ as GPUComputePipelineDescriptor);${dispatch}`,
    `{layout:'auto',compute:${stage}} as GPUComputePipelineDescriptor`
  );
  const timestamps = `const queries=device.createQuerySet({type:'timestamp',count:2});`;
  const timed = `const device=await adapter.requestDevice({requiredFeatures:['timestamp-query']});try{device.pushErrorScope('validation');`;
  const writes = `{querySet:queries,beginningOfPassWriteIndex:0,endOfPassWriteIndex:1}`;
  check(
    "GPUComputePassDescriptor",
    "timestampWrites",
    timestamps + encoder,
    `encoder.beginComputePass(@).end();`,
    `{timestampWrites:${writes}}`,
    submit,
    timed
  );
  check(
    "GPUComputePassTimestampWrites",
    "beginningOfPassWriteIndex endOfPassWriteIndex querySet",
    timestamps + encoder,
    `encoder.beginComputePass({timestampWrites:@}).end();`,
    writes,
    submit,
    timed
  );
  const bundle = `const bundle=device.createRenderBundleEncoder(@).finish();print(bundle instanceof window.GPURenderBundle);`;
  const bundleDesc = `{colorFormats:['rgba8unorm'],depthStencilFormat:'depth24plus-stencil8',sampleCount:1,depthReadOnly:true,stencilReadOnly:true}`;
  check(
    "GPURenderBundleEncoderDescriptor",
    "depthReadOnly stencilReadOnly",
    "",
    bundle,
    bundleDesc
  );
  check(
    "GPURenderPassLayout",
    "colorFormats depthStencilFormat sampleCount",
    "",
    bundle,
    `{colorFormats:['rgba8unorm'],depthStencilFormat:'depth24plus-stencil8',sampleCount:1}`
  );
  const view = `const view=texture.createView({dimension:'2d',arrayLayerCount:1,mipLevelCount:1});`;
  const target = texture + view + encoder;
  const clear = `{r:0.25,g:0.5,b:0.75,a:1}`;
  const color = `{view,loadOp:'clear',storeOp:'store',clearValue:${clear}}`;
  const pass = `const p=encoder.beginRenderPass(@);p.end();`;
  const attachment = pass.replace("@", "{colorAttachments:[@]}");
  check(
    "GPUColorDict",
    "a b g r",
    target,
    attachment.replace("@", color.replace(clear, "@")),
    clear,
    submit
  );
  check(
    "GPURenderPassColorAttachment",
    "clearValue loadOp storeOp view",
    target,
    attachment,
    color,
    submit
  );
  check(
    "GPURenderPassColorAttachment",
    "resolveTarget",
    target +
      `const multi=device.createTexture({size:[8,8],format:'rgba8unorm',sampleCount:4,usage:16});`,
    attachment,
    `{view:multi.createView(),resolveTarget:view,loadOp:'clear',storeOp:'discard'}`,
    submit
  );
  check(
    "GPURenderPassColorAttachment",
    "depthSlice",
    encoder +
      `const volume=device.createTexture({size:[8,8,2],dimension:'3d',format:'rgba8unorm',usage:16});`,
    attachment,
    `{view:volume.createView(),depthSlice:1,loadOp:'clear',storeOp:'store'}`,
    submit
  );
  const depth = `const depth=device.createTexture({size:[8,8],format:'depth24plus-stencil8',usage:16});`;
  const stencil = `{view:depth.createView(),depthClearValue:1,depthLoadOp:'clear',depthStoreOp:'store',depthReadOnly:false,stencilClearValue:3,stencilLoadOp:'clear',stencilStoreOp:'store',stencilReadOnly:false}`;
  check(
    "GPURenderPassDepthStencilAttachment",
    "depthClearValue depthLoadOp depthReadOnly depthStoreOp stencilClearValue stencilLoadOp stencilReadOnly stencilStoreOp view",
    target + depth,
    pass.replace("@", `{colorAttachments:[${color}],depthStencilAttachment:@}`),
    stencil,
    submit
  );
  check(
    "GPURenderPassDescriptor",
    "colorAttachments depthStencilAttachment maxDrawCount occlusionQuerySet",
    target + depth + `const q=device.createQuerySet({type:'occlusion',count:1});`,
    pass,
    `{colorAttachments:[${color}],depthStencilAttachment:${stencil},maxDrawCount:3,occlusionQuerySet:q}`,
    submit
  );
  check(
    "GPURenderPassDescriptor",
    "timestampWrites",
    target + timestamps,
    pass,
    `{colorAttachments:[${color}],timestampWrites:${writes}}`,
    submit,
    timed
  );
  check(
    "GPURenderPassTimestampWrites",
    "beginningOfPassWriteIndex endOfPassWriteIndex querySet",
    target + timestamps,
    pass.replace("@", `{colorAttachments:[${color}],timestampWrites:@}`),
    writes,
    submit,
    timed
  );
  const renderShader = `const shader=device.createShaderModule({code:'@vertex fn vs(@location(0) xy:vec2f)->@builtin(position) vec4f{return vec4f(xy,0,1);} @fragment fn fs()->@location(0) vec4f{return vec4f(1,0,0,1);}'});`;
  const attribute = `{format:'float32x2',offset:0,shaderLocation:0}`;
  const vertexBuffer = `{arrayStride:8,attributes:[${attribute}],stepMode:'vertex'}`;
  const vertex = `{module:shader,entryPoint:'vs',buffers:[${vertexBuffer}]}`;
  const component = `{srcFactor:'src-alpha',dstFactor:'one-minus-src-alpha',operation:'add'}`;
  const blend = `{color:${component},alpha:${component}}`;
  const output = `{format:'rgba8unorm',writeMask:15,blend:${blend}}`;
  const fragment = `{module:shader,entryPoint:'fs',targets:[${output}]}`;
  const primitive = `{topology:'triangle-strip',stripIndexFormat:'uint16',frontFace:'ccw',cullMode:'back',unclippedDepth:false}`;
  const face = `{compare:'always',failOp:'keep',depthFailOp:'zero',passOp:'replace'}`;
  const depthState = `{format:'depth24plus-stencil8',depthCompare:'less',depthWriteEnabled:true,depthBias:1,depthBiasClamp:0,depthBiasSlopeScale:1,stencilFront:${face},stencilBack:${face},stencilReadMask:255,stencilWriteMask:127}`;
  const multisample = `{count:4,mask:15,alphaToCoverageEnabled:true}`;
  const pipeline = `{layout:'auto',vertex:${vertex},fragment:${fragment},primitive:${primitive},depthStencil:${depthState},multisample:${multisample}}`;
  const create = `const p=device.createRenderPipeline(@);print(p instanceof window.GPURenderPipeline);`;
  check(
    "GPURenderPipelineDescriptor",
    "depthStencil fragment multisample primitive vertex",
    renderShader,
    create,
    pipeline
  );
  function state(owner: string, keys: string, part: string) {
    const nested = pipeline.replace(part, "@");
    if (nested === pipeline) {
      throw Error("Missing render state " + owner);
    }
    check(owner, keys, renderShader, create.replace("@", nested), part);
  }
  state("GPUVertexState", "buffers", vertex);
  state("GPUVertexBufferLayout", "arrayStride attributes stepMode", vertexBuffer);
  state("GPUVertexAttribute", "format offset shaderLocation", attribute);
  state("GPUFragmentState", "targets", fragment);
  state("GPUColorTargetState", "blend format writeMask", output);
  state("GPUBlendState", "alpha color", blend);
  state("GPUBlendComponent", "dstFactor operation srcFactor", component);
  state(
    "GPUPrimitiveState",
    "cullMode frontFace stripIndexFormat topology unclippedDepth",
    primitive
  );
  state(
    "GPUDepthStencilState",
    "depthBias depthBiasClamp depthBiasSlopeScale depthCompare depthWriteEnabled format stencilBack stencilFront stencilReadMask stencilWriteMask",
    depthState
  );
  state("GPUStencilFaceState", "compare depthFailOp failOp passOp", face);
  state("GPUMultisampleState", "alphaToCoverageEnabled count mask", multisample);
}

// Vulkan exposes EXT_texture_norm16 on the hardware WebGL2 context. Upload
// exactly two pixels, then verify the same dimensions reject a short buffer.
export function normalizedTextures({ run }: ReturnType<typeof secureBrowser>) {
  for (const channels of ["R", "RG", "RGB", "RGBA"]) {
    const format = channels === "R" ? "RED" : channels;
    for (const signed of [false, true]) {
      const key = channels + "16" + (signed ? "_SNORM" : "") + "_EXT";
      const program = run(
        "EXT_texture_norm16." + key,
        `
const gl=window.document.createElement('canvas').getContext('webgl2')!;
const ext=gl.getExtension('EXT_texture_norm16');
if(!ext)throw Error('EXT_texture_norm16 required');
const value=ext.${key};
const pixels=new ${signed ? "Int16Array" : "Uint16Array"}(${channels.length * 2});
pixels.fill(${signed ? "-32768" : "65535"});
const texture=gl.createTexture();
try{
  gl.bindTexture(gl.TEXTURE_2D,texture);
  gl.texStorage2D(gl.TEXTURE_2D,1,value,2,1);
  const upload=(data:typeof pixels)=>gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,2,1,gl.${format},gl.${signed ? "SHORT" : "UNSIGNED_SHORT"},data);
  upload(pixels);
  if(gl.getError()!==gl.NO_ERROR)throw Error('16-bit texture upload failed');
  print(value,gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_IMMUTABLE_FORMAT));
  upload(pixels.subarray(1));
  print(gl.getError()===gl.INVALID_OPERATION,gl.getError()===gl.NO_ERROR);
}finally{gl.deleteTexture(texture);}`
      );
      Object.assign(program, { hardwareGPU: true });
    }
  }
}
