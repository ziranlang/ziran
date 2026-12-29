import type { secureBrowser } from "./secure-browser.ts";

export function frameValidation({ run }: ReturnType<typeof secureBrowser>) {
  // The encoder validates options before checking that it has been configured.
  const start = `const frame=new window.VideoFrame(window.document.createElement('canvas'),{timestamp:0});const encoder=new window.VideoEncoder({output(){},error(e){throw e;}});let reads=0;`;
  const end = `try{encoder.encode(frame,options);}catch(e){print(reads,(e as Error).name,encoder.state);}finally{frame.close();encoder.close();}`;
  run(
    "VideoEncoderEncodeOptions.avc",
    start +
      `const options:VideoEncoderEncodeOptions={get avc(){reads++;return {quantizer:12};}};` +
      end
  );
  run(
    "VideoEncoderEncodeOptionsForAvc.quantizer",
    start +
      `const options:VideoEncoderEncodeOptions={avc:{get quantizer(){reads++;return 12;}}};` +
      end
  );
  run(
    "GPUCanvasContext.configure",
    `const ctx=window.document.createElement('canvas').getContext('webgpu') as GPUCanvasContext;print(ctx.getConfiguration()===null);try{Reflect.apply(ctx.configure,ctx,[{format:'rgba8unorm',device:window.navigator.gpu}]);}catch(e){print((e as Error).name,ctx.getConfiguration()===null);}`
  );
}
