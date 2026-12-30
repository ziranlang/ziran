import { print } from "ziran";

export async function main() {
  const gpu = (window.navigator as any).gpu;
  const device = await (await gpu.requestAdapter()).requestDevice();
  device.pushErrorScope("validation");
  const shader = device.createShaderModule({
    code: "@vertex fn vs(@location(0) xy:vec2f)->@builtin(position) vec4f{return vec4f(xy,0,1);} @fragment fn fs()->@location(0) vec4f{return vec4f(1,0,0,1);}"
  });
  const attribute = { format: "float32x2", offset: 0, shaderLocation: 0 };
  const buffer = { arrayStride: 8, stepMode: "vertex", attributes: [attribute] };
  const component = {
    srcFactor: "src-alpha",
    dstFactor: "one-minus-src-alpha",
    operation: "add"
  };
  const target = {
    format: "rgba8unorm",
    writeMask: 15,
    blend: { color: component, alpha: component }
  };
  const face = {
    compare: "always",
    failOp: "keep",
    depthFailOp: "zero",
    passOp: "replace"
  };
  const group = device.createBindGroupLayout({ entries: [] });
  const layout = device.createPipelineLayout({ bindGroupLayouts: [group] });
  const desc: any = {
    label: "snapshot",
    layout,
    vertex: { module: shader, buffers: [buffer] },
    fragment: { module: shader, targets: [target] },
    primitive: {
      topology: "triangle-strip",
      stripIndexFormat: "uint16",
      frontFace: "ccw",
      cullMode: "back",
      unclippedDepth: false
    },
    depthStencil: {
      format: "depth24plus-stencil8",
      depthCompare: "less",
      depthWriteEnabled: true,
      depthBias: 1,
      depthBiasClamp: 0,
      depthBiasSlopeScale: 1,
      stencilFront: face,
      stencilBack: face,
      stencilReadMask: 255,
      stencilWriteMask: 127
    },
    multisample: { count: 4, mask: 15, alphaToCoverageEnabled: true }
  };
  const pending = device.createRenderPipelineAsync(desc);
  desc.label = "changed";
  desc.layout = "auto";
  attribute.offset = 8;
  const pipeline = await pending;
  if (
    pipeline.label !== "snapshot" ||
    !(pipeline instanceof (window as any).GPURenderPipeline)
  ) {
    throw Error("Pipeline snapshot");
  }
  const first = pipeline.getBindGroupLayout(0);
  first.label = "changed";
  const second = pipeline.getBindGroupLayout(0);
  if (first === second || second.label !== "") {
    throw Error("Layout wrapper identity");
  }
  device.createBindGroup({ layout: second, entries: [] });
  if (await device.popErrorScope()) {
    throw Error("Valid pipeline rejected");
  }
  async function invalid(key: string) {
    device.pushErrorScope("validation");
    device.createRenderPipeline(desc);
    if (
      !((await device.popErrorScope()) instanceof (window as any).GPUValidationError)
    ) {
      throw Error("Missing validation for " + key);
    }
  }
  await invalid("attribute bounds");
  attribute.offset = 0;
  attribute.format = "uint32x2";
  await invalid("shader scalar");
  attribute.format = "float32x2";
  buffer.attributes.push(attribute);
  await invalid("duplicate location");
  buffer.attributes.pop();
  desc.vertex.entryPoint = "fs";
  await invalid("stage");
  desc.vertex.entryPoint = "vs";
  desc.fragment.entryPoint = "absent";
  await invalid("entry");
  desc.fragment.entryPoint = "fs";
  desc.primitive.topology = "triangle-list";
  await invalid("strip format");
  desc.primitive.topology = "triangle-strip";
  desc.primitive.unclippedDepth = true;
  await invalid("depth clip feature");
  desc.primitive.unclippedDepth = false;
  desc.depthStencil.format = "depth24plus";
  await invalid("stencil aspect");
  desc.depthStencil.format = "depth24plus-stencil8";
  desc.depthStencil.depthCompare = undefined;
  await invalid("depth compare");
  desc.depthStencil.depthCompare = "always";
  component.operation = "min";
  await invalid("min factors");
  component.operation = "add";
  target.writeMask = 16;
  await invalid("write mask");
  target.writeMask = 15;
  desc.multisample.count = 1;
  await invalid("alpha coverage");
  desc.multisample.count = 2;
  device.pushErrorScope("validation");
  let rejected = false;
  try {
    await device.createRenderPipelineAsync(desc);
  } catch (e: any) {
    rejected =
      e instanceof (window as any).GPUPipelineError && e.reason === "validation";
  }
  if (!rejected) {
    throw Error("Expected pipeline validation rejection");
  }
  desc.multisample.count = 4;
  face.passOp = "bad";
  const bad = device.createRenderPipelineAsync(desc);
  rejected = false;
  try {
    await bad;
  } catch (e: any) {
    rejected = e.name === "TypeError";
  }
  if (!rejected || (await device.popErrorScope())) {
    throw Error("Wrong async error channel");
  }
  face.passOp = "keep";
  device.pushErrorScope("validation");
  const auto = device.createRenderPipeline(desc);
  if (await device.popErrorScope()) {
    throw Error("Auto layout rejected");
  }
  device.pushErrorScope("validation");
  auto.getBindGroupLayout(0);
  if (!(await device.popErrorScope())) {
    throw Error("Invented group in inferred layout");
  }
  const other = await (await gpu.requestAdapter()).requestDevice();
  desc.layout = other.createPipelineLayout({ bindGroupLayouts: [] });
  await invalid("foreign layout");
  other.destroy();
  desc.layout = "auto";
  device.pushErrorScope("validation");
  const specialized = device.createShaderModule({
    code: "override c:f32; @vertex fn vs(@location(0) xy:vec2f)->@builtin(position) vec4f{return vec4f(xy,0,1);} @fragment fn fs()->@location(0) vec4f{return vec4f(c,0,0,1);} @fragment fn alt()->@location(0) vec4f{return vec4f(0,1,0,1);}"
  });
  desc.vertex.module = specialized;
  desc.fragment.module = specialized;
  desc.fragment.constants = { c: 0.5 };
  device.createRenderPipeline(desc);
  if (await device.popErrorScope()) {
    throw Error("Stage-specific override rejected");
  }
  desc.fragment.constants = {};
  await invalid("missing override");
  desc.fragment.entryPoint = undefined;
  await invalid("ambiguous fragment entry");
  device.destroy();
  print("CPU GPU render pipelines passed");
}
