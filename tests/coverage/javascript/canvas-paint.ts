import type { browserProbes } from "./browser.ts";

const canvas = `const canvas=document.createElement('canvas');canvas.width=8;canvas.height=8;`;
const paint =
  canvas +
  `const c=canvas.getContext('2d')!;const pixel=(x:number,y:number)=>c.getImageData(x,y,1,1).data.join();`;
const tile = `const tile=document.createElement('canvas');tile.width=2;tile.height=1;const brush=tile.getContext('2d')!;brush.fillStyle='red';brush.fillRect(0,0,1,1);brush.fillStyle='blue';brush.fillRect(1,0,1,1);`;
const pattern = paint + tile + `const p=c.createPattern(tile,'repeat')!;`;
const linear = paint + `const g=c.createLinearGradient(0,0,8,0);`;
const fill = `c.fillStyle=g;c.fillRect(0,0,8,8);`;
const bands =
  `g.addColorStop(0,'red');g.addColorStop(0.5,'red');g.addColorStop(0.5,'blue');g.addColorStop(1,'blue');` +
  fill;
const reject = (expr: string) =>
  `try{${expr};print('accepted');}catch(e){print((e as Error).name);}`;

export function canvasPaint({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "CanvasGradient",
    linear +
      `print(g instanceof window.CanvasGradient,Object.prototype.toString.call(g));` +
      reject("Reflect.construct(window.CanvasGradient,[])")
  );
  group("CanvasGradient", linear, {
    prototype: `print(Object.getPrototypeOf(g)===window.CanvasGradient.prototype,g.constructor===window.CanvasGradient);`,
    addColorStop:
      reject(`g.addColorStop(2,'red')`) +
      reject(`g.addColorStop(0,'not-a-color')`) +
      `g.addColorStop(0,'lime');${fill}print(pixel(3,3));`
  });
  run(
    "CanvasFillStrokeStyles.createLinearGradient",
    linear + bands + `print(pixel(1,1),pixel(6,1));`
  );
  run(
    "CanvasFillStrokeStyles.createRadialGradient",
    paint +
      `const g=c.createRadialGradient(4,4,0,4,4,4);${bands}print(pixel(4,4),pixel(0,0));` +
      reject("c.createRadialGradient(0,0,-1,0,0,3)")
  );
  run(
    "CanvasFillStrokeStyles.createConicGradient",
    paint + `const g=c.createConicGradient(0,4,4);${bands}print(pixel(4,1),pixel(4,6));`
  );
  run(
    "CanvasFillStrokeStyles.createPattern",
    pattern +
      `c.fillStyle=p;c.fillRect(0,0,8,8);print(pixel(0,0),pixel(1,0),pixel(2,1));` +
      reject(`c.createPattern(tile,'invalid')`)
  );
  run(
    "CanvasPattern",
    pattern +
      `print(p instanceof window.CanvasPattern,Object.prototype.toString.call(p));` +
      reject("Reflect.construct(window.CanvasPattern,[])")
  );
  group("CanvasPattern", pattern, {
    prototype: `print(Object.getPrototypeOf(p)===window.CanvasPattern.prototype,p.constructor===window.CanvasPattern);`,
    setTransform:
      `c.fillStyle=p;c.fillRect(0,0,2,1);p.setTransform({e:1});c.fillRect(0,1,2,1);print(pixel(0,0),pixel(0,1),pixel(1,1));` +
      reject("p.setTransform({a:1,m11:2})")
  });
  run(
    "CanvasState.isContextLost",
    paint +
      `print(c.isContextLost());c.reset();print(c.isContextLost(),c.canvas===canvas);`
  );
  run(
    "CanvasShadowStyles.shadowBlur",
    paint +
      `c.shadowBlur=4.5;c.save();c.shadowBlur=-1;print(c.shadowBlur);c.shadowBlur=0;print(c.shadowBlur);c.restore();print(c.shadowBlur);`
  );
  run(
    "CanvasImageSmoothing.imageSmoothingQuality",
    paint +
      `print(c.imageSmoothingQuality);c.save();c.imageSmoothingQuality='high';print(c.imageSmoothingQuality);c.restore();print(c.imageSmoothingQuality);`
  );
  for (const [key, value] of [
    ["direction", "rtl"],
    ["fontKerning", "none"],
    ["fontStretch", "expanded"],
    ["fontVariantCaps", "small-caps"],
    ["letterSpacing", "3px"],
    ["wordSpacing", "4px"],
    ["textRendering", "geometricPrecision"]
  ]) {
    run(
      "CanvasTextDrawingStyles." + key,
      paint +
        `const before=c.${key};c.save();c.${key}='${value}';print(c.${key});Reflect.set(c,'${key}','invalid');print(c.${key});c.restore();print(c.${key}===before);`
    );
  }
  for (const [key, value] of [
    ["colorSpace", "'display-p3'"],
    ["willReadFrequently", "true"],
    ["desynchronized", "true"]
  ]) {
    run(
      "CanvasRenderingContext2DSettings." + key,
      canvas +
        `let reads=0;const options:CanvasRenderingContext2DSettings={get ${key}(){reads++;return ${value} as const;}};const c=canvas.getContext('2d',options)!;print(reads,c.getContextAttributes().${key});`
    );
  }
  run(
    "ImageDataSettings.colorSpace",
    `const options:ImageDataSettings={colorSpace:'display-p3'};const image=new window.ImageData(2,1,options);options.colorSpace='srgb';print(image.colorSpace,new window.ImageData(1,1,options).colorSpace);`
  );
  run(
    "ImageDataSettings.pixelFormat",
    `const options:ImageDataSettings={pixelFormat:'rgba-float16'};const image=new window.ImageData(2,1,options);print(Object.prototype.toString.call(image.data),image.data.byteLength,image.data.length);`
  );
  run(
    "HTMLCanvasElement.transferControlToOffscreen",
    canvas +
      `const off=canvas.transferControlToOffscreen();print(off instanceof window.OffscreenCanvas,off.width,off.height);` +
      reject(`canvas.getContext('2d')`) +
      reject("canvas.transferControlToOffscreen()")
  );
  run(
    "HTMLCanvasElement.toBlob",
    paint +
      `c.fillRect(0,0,2,2);const blob=await new Promise<Blob|null>(resolve=>canvas.toBlob(resolve));print(blob!.type,new Uint8Array(await blob!.slice(0,8).arrayBuffer()).join());`,
    true
  );
  run(
    "ImageEncodeOptions.type",
    `const c=new window.OffscreenCanvas(4,4);c.getContext('2d')!.fillRect(0,0,4,4);const o:ImageEncodeOptions={type:'image/png'};print((await c.convertToBlob(o)).type);o.type='image/jpeg';print((await c.convertToBlob(o)).type);`,
    true
  );
  run(
    "ImageEncodeOptions.quality",
    `const c=new window.OffscreenCanvas(32,32);const ctx=c.getContext('2d')!;for(let x=0;x<32;x++)for(let y=0;y<32;y++){ctx.fillStyle=(x+y)%2?'red':'blue';ctx.fillRect(x,y,1,1);}const o:ImageEncodeOptions={type:'image/jpeg',quality:0.1};const a=await c.convertToBlob(o);o.quality=1;const b=await c.convertToBlob(o);print(a.type,b.type,a.size<b.size);`,
    true
  );
}
