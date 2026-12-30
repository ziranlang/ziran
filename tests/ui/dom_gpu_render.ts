import { print } from "ziran";

export async function main() {
  const adapter = await (window.navigator as any).gpu.requestAdapter();
  const device = await adapter.requestDevice();
  device.pushErrorScope("validation");
  const result = device.createBuffer({ size: 64, usage: 9 });
  const tex = device.createTexture({
    size: [4, 2, 2],
    format: "rgba8unorm",
    usage: 19,
    mipLevelCount: 2
  });
  const view = tex.createView({ baseMipLevel: 1, baseArrayLayer: 1, dimension: "2d" });
  const src = { texture: tex, mipLevel: 1, origin: [0, 0, 1] };
  const enc = device.createCommandEncoder();
  enc.copyTextureToBuffer(src, { buffer: result }, [2]);
  const color = { r: 0.25, g: 0.5, b: 0.75, a: 1 };
  const attachment = { view, clearValue: color, loadOp: "clear", storeOp: "store" };
  const pass = enc.beginRenderPass({
    label: "clear",
    colorAttachments: [null, attachment]
  });
  color.r = 0;
  if (pass.label !== "clear") {
    throw Error("Pass label");
  }
  pass.pushDebugGroup("state");
  pass.setViewport(0, 0, 2, 1, 0, 1);
  pass.setScissorRect(0, 0, 1, 1);
  pass.setBlendConstant([1, 0, 0, 1]);
  pass.setStencilReference(3);
  pass.insertDebugMarker("done");
  pass.popDebugGroup();
  pass.end();
  enc
    .beginRenderPass({ colorAttachments: [{ view, loadOp: "load", storeOp: "store" }] })
    .end();
  enc.copyTextureToBuffer(src, { buffer: result, offset: 8 }, [2]);
  enc.copyTextureToBuffer(
    { texture: tex, mipLevel: 1 },
    { buffer: result, offset: 16 },
    [2]
  );
  const volume = device.createTexture({
    size: [2, 1, 2],
    dimension: "3d",
    format: "bgra8unorm",
    usage: 17
  });
  enc
    .beginRenderPass({
      colorAttachments: [
        {
          view: volume.createView(),
          depthSlice: 1,
          clearValue: [1, 0, 0, 1],
          loadOp: "clear",
          storeOp: "store"
        }
      ]
    })
    .end();
  enc.copyTextureToBuffer(
    { texture: volume, origin: [0, 0, 1] },
    { buffer: result, offset: 24 },
    [2]
  );
  enc.copyTextureToBuffer({ texture: volume }, { buffer: result, offset: 32 }, [2]);
  const ms = device.createTexture({
    size: [2],
    format: "rgba8unorm",
    sampleCount: 4,
    usage: 16
  });
  enc
    .beginRenderPass({
      colorAttachments: [
        {
          view: ms.createView(),
          resolveTarget: view,
          loadOp: "clear",
          clearValue: [0, 1, 0, 1],
          storeOp: "discard"
        }
      ]
    })
    .end();
  enc.copyTextureToBuffer(src, { buffer: result, offset: 40 }, [2]);
  enc
    .beginRenderPass({
      colorAttachments: [{ view, loadOp: "load", storeOp: "discard" }]
    })
    .end();
  enc.copyTextureToBuffer(src, { buffer: result, offset: 48 }, [2]);
  const depth = device.createTexture({ size: [1], format: "depth32float", usage: 17 });
  enc
    .beginRenderPass({
      colorAttachments: [],
      depthStencilAttachment: {
        view: depth.createView(),
        depthLoadOp: "clear",
        depthStoreOp: "store",
        depthClearValue: 0.5
      }
    })
    .end();
  enc.copyTextureToBuffer({ texture: depth }, { buffer: result, offset: 56 }, [1]);
  const stencil = device.createTexture({ size: [1], format: "stencil8", usage: 17 });
  enc
    .beginRenderPass({
      colorAttachments: [],
      depthStencilAttachment: {
        view: stencil.createView(),
        stencilLoadOp: "clear",
        stencilStoreOp: "store",
        stencilClearValue: 259
      }
    })
    .end();
  enc.copyTextureToBuffer({ texture: stencil }, { buffer: result, offset: 60 }, [1]);
  const combined = device.createTexture({
    size: [2],
    format: "depth24plus-stencil8",
    usage: 16
  });
  const queryPass = enc.beginRenderPass({
    colorAttachments: [attachment],
    maxDrawCount: 3,
    occlusionQuerySet: device.createQuerySet({ type: "occlusion", count: 1 }),
    depthStencilAttachment: {
      view: combined.createView(),
      depthLoadOp: "clear",
      depthStoreOp: "store",
      depthClearValue: 1,
      stencilLoadOp: "clear",
      stencilStoreOp: "store",
      stencilClearValue: 3
    }
  });
  queryPass.beginOcclusionQuery(0);
  queryPass.endOcclusionQuery();
  queryPass.end();
  const commands = enc.finish();
  device.queue.writeTexture(src, new Uint8Array([7, 8, 9, 10]), {}, [1]);
  device.queue.submit([commands]);
  if (await device.popErrorScope()) {
    throw Error("Valid CPU pass rejected");
  }
  await result.mapAsync(1);
  const data = new Uint8Array(result.getMappedRange());
  if (
    data[0] !== 7 ||
    data[8] !== 64 ||
    data[9] !== 128 ||
    data[10] !== 191 ||
    data[15] !== 255 ||
    data[16] !== 0 ||
    data[24] !== 0 ||
    data[26] !== 255 ||
    data[32] !== 0 ||
    data[41] !== 255 ||
    data[47] !== 255 ||
    data[49] !== 0 ||
    data[55] !== 0 ||
    data[59] !== 63 ||
    data[60] !== 3
  ) {
    throw Error("CPU render bytes differ");
  }
  result.unmap();
  for (const desc of [
    { colorAttachments: [] },
    { colorAttachments: [attachment, attachment] },
    {
      colorAttachments: [
        { view: volume.createView(), depthSlice: 2, loadOp: "clear", storeOp: "store" }
      ]
    },
    {
      colorAttachments: [],
      depthStencilAttachment: {
        view: depth.createView(),
        depthLoadOp: "clear",
        depthStoreOp: "store",
        depthClearValue: 2
      }
    }
  ]) {
    device.pushErrorScope("validation");
    const bad = device.createCommandEncoder();
    bad.beginRenderPass(desc).end();
    bad.finish();
    if (!(await device.popErrorScope())) {
      throw Error("Invalid attachment accepted");
    }
  }
  let rejected = false;
  try {
    device.createCommandEncoder().beginRenderPass({
      colorAttachments: [
        { view, loadOp: "clear", storeOp: "store", clearValue: [Infinity, 0, 0, 0] }
      ]
    });
  } catch (e) {
    rejected = e instanceof TypeError;
  }
  if (!rejected) {
    throw Error("Nonfinite clear accepted");
  }
  device.pushErrorScope("validation");
  const locked = device.createCommandEncoder();
  locked.beginRenderPass({ colorAttachments: [attachment] });
  locked.finish();
  if (!(await device.popErrorScope())) {
    throw Error("Unended pass accepted");
  }
  device.pushErrorScope("validation");
  const bounds = device.createCommandEncoder();
  const clipped = bounds.beginRenderPass({ colorAttachments: [attachment] });
  clipped.setScissorRect(1, 0, 2, 1);
  clipped.end();
  bounds.finish();
  if (!(await device.popErrorScope())) {
    throw Error("Out-of-range scissor accepted");
  }
  device.pushErrorScope("validation");
  const pending = device.createCommandEncoder();
  pending
    .beginRenderPass({
      colorAttachments: [{ view, loadOp: "clear", storeOp: "store" }]
    })
    .end();
  pending
    .beginRenderPass({
      colorAttachments: [{ view: ms.createView(), loadOp: "load", storeOp: "store" }]
    })
    .end();
  const batch = pending.finish();
  ms.destroy();
  device.queue.submit([batch]);
  if (!(await device.popErrorScope())) {
    throw Error("Destroyed attachment submitted");
  }
  const read = device.createCommandEncoder();
  read.copyTextureToBuffer(src, { buffer: result }, [2]);
  device.queue.submit([read.finish()]);
  await result.mapAsync(1);
  if (new Uint8Array(result.getMappedRange())[1] !== 128) {
    throw Error("Rejected pass modified texture");
  }
  result.unmap();
  device.destroy();
  print("CPU GPU render readback passed");
}
