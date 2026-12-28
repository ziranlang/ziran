import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Read pixels inside or outside each shape, away from antialiased edges.
export function canvas(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `const el=document.createElement("canvas");el.width=16;el.height=16;const c=el.getContext("2d")!;`;
  const pixels =
    setup +
    `function alpha(x:number,y:number){return c.getImageData(x,y,1,1).data[3];}`;
  run(
    "HTMLCanvasElement.getContext",
    setup + `print(c===el.getContext("2d"),el.getContext("webgl")===null);`
  );
  run(
    "HTMLCanvasElement.toDataURL",
    setup +
      `print(el.toDataURL().startsWith("data:image/png;base64,"));el.width=0;print(el.toDataURL());`
  );
  run(
    "CanvasRenderingContext2D.canvas",
    setup + `print(c.canvas===el);el.width=21;print(c.canvas.width);`
  );
  run(
    "CanvasSettings.getContextAttributes",
    setup + `const a=c.getContextAttributes();print(a.alpha,a.colorSpace);`
  );
  // Keep the first read separate. Chromium 156 returns transparent black until
  // the backing bitmap is initialized, even with alpha disabled.
  run(
    "CanvasRenderingContext2DSettings.alpha",
    `const el=document.createElement("canvas"),c=el.getContext("2d",{alpha:false})!;function read(){print(c.getImageData(0,0,1,1).data.join(","));}
   print(c.getContextAttributes().alpha);read();c.fillRect(0,0,0,0);read();c.fillRect(1,1,2,2);read();
   c.fillStyle="#008800";c.fillRect(0,0,3,3);read();c.clearRect(0,0,2,2);read();
   c.reset();read();el.width=el.width;read();el.width=10;read();c.save();read();c.restore();
   el.height=8;c.beginPath();c.fill();c.measureText("x");read();c.rect(1,1,2,2);read();c.fill();read();
   el.width=12;c.translate(0,0);read();el.width=14;c.fillText("",0,0);read();
   el.width=16;c.putImageData(c.createImageData(1,1),2,2);read();`
  );
  group("CanvasRect", pixels, {
    fillRect: `c.fillRect(2,2,6,6);print(alpha(3,3),alpha(9,9));`,
    strokeRect: `c.lineWidth=2;c.strokeRect(2,2,8,8);print(alpha(2,5),alpha(5,5));`,
    clearRect: `c.fillRect(0,0,10,10);c.clearRect(2,2,4,4);print(alpha(1,1),alpha(3,3));`
  });
  group("CanvasImageData", pixels, {
    createImageData: `const a=c.createImageData(3,4);print(a.width,a.height,a.data.length,a.data[3]);`,
    getImageData: `c.fillStyle="#336699";c.fillRect(0,0,2,2);print(c.getImageData(1,1,2,1).data.join(","));`,
    putImageData: `const a=c.createImageData(1,1);a.data[3]=255;c.translate(4,4);c.putImageData(a,1,1);print(alpha(1,1),alpha(5,5));`
  });
  run(
    "CanvasUserInterface.drawFocusIfNeeded",
    setup +
      `const button=document.createElement('button');el.append(button);c.rect(1,1,5,5);print(c.drawFocusIfNeeded(button),c.getImageData(1,1,1,1).data[3],c.isPointInPath(3,3));`
  );
  // Compare ink bounds without depending on the host font's exact glyph sizes.
  for (const field of ["actualBoundingBoxAscent", "actualBoundingBoxDescent"]) {
    run(
      "TextMetrics." + field,
      setup +
        `c.font='32px sans-serif';const small=c.measureText('Hg').${field};print(c.measureText('').${field}===0,small>0);c.font='64px sans-serif';print(c.measureText('Hg').${field}>small);`
    );
  }
  textMetrics(p);
  group("CanvasState", pixels, {
    save: `c.lineWidth=3;c.save();c.lineWidth=6;c.save();c.lineWidth=9;c.restore();print(c.lineWidth);c.restore();print(c.lineWidth);`,
    restore: `c.save();c.translate(5,4);c.restore();c.restore();print(c.getTransform().e,c.getTransform().f);`,
    reset: `c.fillRect(0,0,4,4);c.lineWidth=5;c.reset();print(alpha(1,1),c.lineWidth);`
  });
  const matrix =
    setup + `function show(){const m=c.getTransform();print(m.a,m.b,m.c,m.d,m.e,m.f);}`;
  group("CanvasTransform", matrix, {
    getTransform: `const old=c.getTransform();c.translate(2,3);print(old.e,old.f);show();`,
    setTransform: `c.translate(4,8);c.setTransform(2,1,3,4,5,6);show();`,
    resetTransform: `c.translate(3,5);c.scale(2,3);c.resetTransform();show();`,
    transform: `c.scale(2,3);c.transform(1,0,0,1,5,6);show();`,
    scale: `c.scale(2,4);show();`,
    translate: `c.translate(4,-2);c.translate(2,7);show();`,
    rotate: `c.rotate(Math.PI/2);const m=c.getTransform();print(Math.abs(m.a)<1e-6,Math.round(m.b),Math.round(m.c));`
  });
  const square = pixels + `c.rect(2,2,8,8);`;
  group("CanvasDrawPath", square, {
    beginPath: `print(c.isPointInPath(5,5));c.beginPath();print(c.isPointInPath(5,5));`,
    fill: `c.fill();print(alpha(4,4),alpha(11,11));`,
    stroke: `c.lineWidth=2;c.stroke();print(alpha(2,5),alpha(5,5));`,
    clip: `c.clip();c.fillRect(0,0,16,16);print(alpha(4,4),alpha(12,12));`,
    isPointInPath: `print(c.isPointInPath(4,4),c.isPointInPath(13,13));`,
    isPointInStroke: `c.lineWidth=2;print(c.isPointInStroke(2,5),c.isPointInStroke(5,5));`
  });
  group("CanvasPath", setup, {
    rect: `c.rect(3,3,7,7);print(c.isPointInPath(6,6),c.isPointInPath(1,1));`,
    arc: `c.arc(8,8,5,0,2*Math.PI);print(c.isPointInPath(8,8),c.isPointInPath(1,1));`,
    ellipse: `c.ellipse(8,8,6,2,0,0,2*Math.PI);print(c.isPointInPath(12,8),c.isPointInPath(8,12));`,
    closePath: `c.moveTo(1,1);c.lineTo(9,1);c.lineTo(9,9);print(c.isPointInStroke(5,5));c.closePath();print(c.isPointInStroke(5,5));`,
    moveTo: `c.moveTo(1,1);c.moveTo(9,1);c.lineTo(9,9);print(c.isPointInStroke(5,1),c.isPointInStroke(9,5));`,
    lineTo: `c.moveTo(1,2);c.lineTo(9,2);print(c.isPointInStroke(4,2),c.isPointInStroke(5,7));`,
    quadraticCurveTo: `c.moveTo(0,0);c.quadraticCurveTo(8,16,16,0);print(c.isPointInPath(8,4),c.isPointInPath(8,12));`,
    bezierCurveTo: `c.moveTo(0,0);c.bezierCurveTo(0,12,16,12,16,0);print(c.isPointInPath(8,5),c.isPointInPath(8,12));`
  });
  run(
    "CanvasPath.arcTo",
    setup +
      `
 c.moveTo(0,0);c.arcTo(20,0,20,20,10);
 print(c.isPointInStroke(6,0),c.isPointInStroke(17,3),c.isPointInStroke(20,0),c.isPointInStroke(20,15));
 const path=new Path2D();path.arcTo(0,20,30,20,6);path.arcTo(20,20,20,0,10);
 print(c.isPointInStroke(path,17,17),c.isPointInStroke(path,20,20));
 c.beginPath();c.moveTo(0,0);c.arcTo(10,0,20,0,4);c.arcTo(10,10,20,10,0);
 print(c.isPointInStroke(5,0),c.isPointInStroke(10,8),c.isPointInStroke(15,10));
 try{c.arcTo(0,0,1,1,-1);}catch(e){print((e as Error).name);}`
  );
  run(
    "CanvasPath.roundRect",
    setup +
      `
 c.roundRect(0,0,40,20,[10,0,5]);
 print(c.isPointInPath(1,1),c.isPointInPath(39,1),c.isPointInPath(39.5,19.5),c.isPointInPath(1,19));
 const path=new Path2D();path.roundRect(40,0,-40,20,[{x:20,y:8},0]);
 print(c.isPointInPath(path,1,1),c.isPointInPath(path,38,2),c.isPointInPath(path,2,18),c.isPointInPath(path,35,5));
 c.beginPath();c.roundRect(0,0,40,20,100);print(c.isPointInPath(2,2),c.isPointInPath(10,1));
 c.roundRect(0,20,40,-20,100);print(c.isPointInPath(20,10));
 for(const radii of [[],[1,2,3,4,5],[-1],[{x:1,y:-1}]]){try{c.roundRect(0,0,4,4,radii);}catch(e){print((e as Error).name);}}`
  );
  group("CanvasPathDrawingStyles", setup, {
    getLineDash: `c.setLineDash([2,4]);const d=c.getLineDash();d[0]=7;print(c.getLineDash().join(","));`,
    setLineDash: `c.setLineDash([1,2,3]);print(c.getLineDash().join(","));c.setLineDash([]);print(c.getLineDash().length);`
  });
  for (const [owner, key, value] of [
    ["CanvasCompositing", "globalAlpha", "0.25"],
    ["CanvasImageSmoothing", "imageSmoothingEnabled", "false"],
    ["CanvasPathDrawingStyles", "lineCap", '"round"'],
    ["CanvasPathDrawingStyles", "lineJoin", '"bevel"'],
    ["CanvasPathDrawingStyles", "lineWidth", "3"],
    ["CanvasPathDrawingStyles", "lineDashOffset", "-3"],
    ["CanvasPathDrawingStyles", "miterLimit", "7"],
    ["CanvasShadowStyles", "shadowOffsetX", "5"],
    ["CanvasShadowStyles", "shadowOffsetY", "-2"],
    ["CanvasShadowStyles", "shadowColor", '"#112233"'],
    ["CanvasFillStrokeStyles", "fillStyle", '"#224466"'],
    ["CanvasFillStrokeStyles", "strokeStyle", '"#446622"'],
    ["CanvasTextDrawingStyles", "textAlign", '"right"'],
    ["CanvasTextDrawingStyles", "textBaseline", '"middle"'],
    ["CanvasTextDrawingStyles", "font", '"14px serif"']
  ]) {
    run(
      owner + "." + key,
      setup + `c.save();c.${key}=${value};print(c.${key});c.restore();print(c.${key});`
    );
  }
  run(
    "CanvasDrawImage.drawImage",
    pixels +
      `const src=document.createElement("canvas");src.width=2;src.height=2;src.getContext("2d")!.fillRect(0,0,2,2);c.drawImage(src,3,5);print(alpha(3,5),alpha(2,4));`
  );
  run(
    "CanvasText.measureText",
    setup +
      `print(c.measureText("abc").width>c.measureText("a").width,c.measureText("").width);`
  );
  run(
    "TextMetrics.width",
    setup +
      `const a=c.measureText("hello");c.font="32px serif";print(a.width>0,c.measureText("hello").width>a.width);`
  );
  run(
    "CanvasFilters.filter",
    setup +
      `c.filter="invert(50%)";print(c.filter);c.filter="not-a-filter";print(c.filter);`
  );
  run(
    "CanvasCompositing.globalCompositeOperation",
    setup +
      `c.globalCompositeOperation="copy";print(c.globalCompositeOperation);c.globalCompositeOperation="source-over";print(c.globalCompositeOperation);`
  );
  group("ImageData", setup + `const image=c.createImageData(3,2);`, {
    width: `print(image.width,image.data.length===4*image.height*image.width);`,
    height: `print(image.height,c.createImageData(3,5).height);`,
    data: `const bytes=image.data;bytes[0]=300;bytes[1]=-1;print(image.data===bytes,image.data[0],image.data[1]);`,
    colorSpace: `print(image.colorSpace,c.getImageData(0,0,1,1).colorSpace);`
  });
}

// Check observable pixels and ownership before and after transferring a bitmap.
// Text probes check for ink within the drawing area without depending on a font's exact shape.
export function canvasTransfers(p: Probes) {
  bitmapOptions(p);
  const { run, group } = browserProbes(p);
  const offscreen = `const el=new OffscreenCanvas(4,3);`;
  const element = `const el=document.createElement('canvas');`;
  for (const [name, make] of [
    ["CanvasRenderingContext2D", element + `const value=el.getContext('2d')!;`],
    [
      "OffscreenCanvasRenderingContext2D",
      offscreen + `const value=el.getContext('2d')!;`
    ],
    [
      "ImageBitmapRenderingContext",
      element + `const value=el.getContext('bitmaprenderer')!;`
    ],
    [
      "ImageBitmap",
      offscreen + `el.getContext('2d');const value=el.transferToImageBitmap();`
    ],
    ["TextMetrics", element + `const value=el.getContext('2d')!.measureText('MM');`]
  ]) {
    run(
      name,
      make +
        `print(value instanceof ${name},value.constructor===${name});
      try{Reflect.construct(${name},[]);print('accepted');}catch(e){print((e as Error).name);}`
    );
    run(
      name + ".prototype",
      make +
        `const proto=${name}.prototype;
      print(Object.getPrototypeOf(value)===proto,proto.constructor===${name},Object.prototype.toString.call(value));`
    );
  }
  const off = `const canvas=new OffscreenCanvas(5,3);`;
  const ctx = off + `const c=canvas.getContext('2d')!;`;
  const painted = ctx + `c.fillStyle='#336699';c.fillRect(0,0,3,2);`;
  const bitmap = painted + `const image=canvas.transferToImageBitmap();`;
  const render = `const dst=document.createElement('canvas');dst.width=5;dst.height=3;const view=dst.getContext('bitmaprenderer')!;`;
  run(
    "OffscreenCanvas",
    off +
      `print(canvas.width,canvas.height,canvas instanceof OffscreenCanvas,canvas instanceof EventTarget);
    print(new FocusEvent('focus',{relatedTarget:canvas}).relatedTarget===canvas);
    try{Reflect.construct(FocusEvent,['focus',{relatedTarget:new Path2D()}]);print('accepted');}catch(error){print((error as Error).name);}
    const order:string[]=[];canvas.addEventListener('contextlost',()=>order.push('first'));canvas.oncontextlost=()=>order.push('handler');canvas.addEventListener('contextlost',()=>order.push('last'));canvas.width=9;canvas.dispatchEvent(new Event('contextlost'));print(order.join());`
  );
  group("OffscreenCanvas", off, {
    prototype: `print(Object.getPrototypeOf(canvas)===OffscreenCanvas.prototype,Object.getPrototypeOf(OffscreenCanvas.prototype)===EventTarget.prototype);`,
    getContext: `const c=canvas.getContext('2d');print(!!c,c===canvas.getContext('2d'),canvas.getContext('bitmaprenderer')===null);`,
    transferToImageBitmap: `try{canvas.transferToImageBitmap();}catch(e){print((e as Error).name);} const c=canvas.getContext('2d')!;c.fillRect(0,0,2,1);print(c.getImageData(0,0,1,1).data[3]);const b=canvas.transferToImageBitmap();print(b.width,b.height,c.getImageData(0,0,1,1).data[3]);b.close();`
  });
  for (const dimension of ["width", "height"]) {
    run(
      "OffscreenCanvas." + dimension,
      painted +
        `print(canvas.${dimension},c.getImageData(1,1,1,1).data[3]);canvas.${dimension}=8;print(canvas.width,canvas.height,c===canvas.getContext('2d'),c.getImageData(1,1,1,1).data[3]);`
    );
  }
  run(
    "OffscreenCanvasRenderingContext2D.canvas",
    ctx + `print(c.canvas===canvas);canvas.height=7;print(c.canvas.height);`
  );
  run(
    "ImageBitmapRenderingContext.canvas",
    render + `print(view.canvas===dst);dst.width=9;print(view.canvas.width);`
  );
  run(
    "ImageBitmapRenderingContext.transferFromImageBitmap",
    bitmap +
      render +
      `view.transferFromImageBitmap(image);print(image.width,image.height);const reader=document.createElement('canvas').getContext('2d')!;reader.drawImage(dst,0,0);print(reader.getImageData(1,1,1,1).data.join(','));view.transferFromImageBitmap(null);reader.clearRect(0,0,5,3);reader.drawImage(dst,0,0);print(reader.getImageData(1,1,1,1).data[3]);`
  );
  group("ImageBitmap", bitmap, {
    close: `print(image.width,image.height);image.close();image.close();print(image.width,image.height);`,
    width: `canvas.width=7;print(image.width,canvas.width);image.close();print(image.width);`,
    height: `canvas.height=2;print(image.height,canvas.height);image.close();print(image.height);`
  });
  run(
    "createImageBitmap",
    painted +
      `const b=await createImageBitmap(canvas,1,1,3,1);c.clearRect(0,0,5,3);c.drawImage(b,0,0);print(b.width,b.height,c.getImageData(0,0,3,1).data.join(','));b.close();`,
    true
  );
  run(
    "ImageData",
    `const bytes=new Uint8ClampedArray([10,20,30,255,4,5,6,255]);const image=new ImageData(bytes,2);bytes[0]=223;print(image.width,image.height,image.data===bytes,image.data[0]);`
  );
  run(
    "ImageData.prototype",
    `const image=new ImageData(2,1),ctx=document.createElement('canvas').getContext('2d')!;
      print(Object.getPrototypeOf(image)===ImageData.prototype,image instanceof ImageData,
        ctx.createImageData(1,2) instanceof ImageData,ctx.getImageData(0,0,1,1) instanceof ImageData);`
  );
  const paths = `const c=document.createElement('canvas').getContext('2d')!;const shape=new Path2D();shape.rect(1,1,5,5);`;
  run(
    "Path2D",
    paths +
      `const other=new Path2D(shape);shape.rect(8,8,2,2);print(c.isPointInPath(other,3,3),c.isPointInPath(other,9,9),c.isPointInPath(shape,9,9));`
  );
  run(
    "Path2D.prototype",
    paths +
      `print(Object.getPrototypeOf(shape)===Path2D.prototype,shape instanceof Path2D);`
  );
  run(
    "Path2D.addPath",
    paths +
      `const copy=new Path2D();
    copy.addPath(shape,{a:2,d:3,m41:10,m42:1});
    print(c.isPointInPath(copy,19,13),c.isPointInPath(copy,3,3),c.isPointInPath(shape,3,3));
    copy.addPath(copy,{e:30});print(c.isPointInPath(copy,49,13));
    copy.addPath(shape,{a:0,d:0});copy.addPath(shape,{a:Infinity});
    copy.rect(70,0,5,5);print(c.isPointInPath(copy,3,3),c.isPointInPath(copy,72,2));
    try{copy.addPath(shape,{a:1,m11:2})}catch(e){print((e as Error).name)}
    try{Reflect.apply(copy.addPath,copy,[{}])}catch(e){print((e as Error).name)}`
  );
  for (const method of ["fillText", "strokeText"]) {
    run(
      "CanvasText." + method,
      `const c=document.createElement('canvas').getContext('2d')!;c.font='24px sans-serif';c.${method}('ZX',8,28);const bytes=c.getImageData(0,0,60,36).data;print(bytes.some((x,i)=>i%4===3&&x>0),c.getImageData(80,0,1,1).data[3]);`
    );
  }
}

// Two solid rows distinguish flips and interpolation without depending on fonts.
function bitmapOptions(p: Probes) {
  const { run } = browserProbes(p);
  const src = `const src=new OffscreenCanvas(3,2), paint=src.getContext('2d')!;
    paint.fillStyle='#ff0000';paint.fillRect(0,0,3,1);
    paint.fillStyle='#0000ff';paint.fillRect(0,1,3,1);
    function pixels(b:ImageBitmap){
      const view=new OffscreenCanvas(b.width,b.height).getContext('2d')!;
      view.drawImage(b,0,0);
      const sample=(y:number)=>view.getImageData(0,y,1,1).data.join(',');
      print(b.width,b.height,sample(0),sample(b.height-1));b.close();
    }`;
  for (const [key, choices] of [
    ["colorSpaceConversion", ["default", "none"]],
    ["premultiplyAlpha", ["default", "none", "premultiply"]]
  ] as const) {
    run(
      "ImageBitmapOptions." + key,
      src +
        `
      paint.clearRect(0,0,1,1);
      for(const mode of ${JSON.stringify(choices)} as const){
        const bitmap=await createImageBitmap(src,{${key}:mode});print(mode);pixels(bitmap);
      }
      let returned=false;
      try{const invalid=Reflect.apply(createImageBitmap,window,[src,{${key}:"invalid"}]);returned=true;await invalid;print("accepted");}
      catch(e){print((e as Error).name,returned);}`,
      true
    );
  }
  const conversion = `const seen:string[]=[];
    const options={
      get resizeWidth(){seen.push('width');return 4;},
      get resizeHeight(){seen.push('height');return 6;},
      get resizeQuality(){seen.push('quality');return 'pixelated' as const;},
      get imageOrientation(){seen.push('flip');return 'flipY' as const;}
    };
    const b=await createImageBitmap(src,2,2,-2,-2,options);
    print(seen.join());pixels(b);
    for(const args of [[src,0,0,0,2],[src,0,0,2,0],[src,{resizeWidth:-1}],
      [src,{resizeHeight:4294967296}],[b],[src,{get resizeWidth(){throw new SyntaxError('getter')}}]]){
      let returned=false;
      try{const q=Reflect.apply(createImageBitmap,window,args);returned=true;await q;print('accepted');}
      catch(e){print((e as Error).name,returned);}
    }`;
  for (const dim of ["resizeWidth", "resizeHeight"]) {
    run(
      "ImageBitmapOptions." + dim,
      src +
        (dim === "resizeWidth" ? conversion : "") +
        `
      pixels(await createImageBitmap(src,{${dim}:5}));
      pixels(await createImageBitmap(src,0,0,2,2,{${dim}:3}));
      try{await createImageBitmap(src,{${dim}:0});print('accepted');}catch(e){print((e as Error).name);}`,
      true
    );
  }
  run(
    "ImageBitmapOptions.imageOrientation",
    src +
      `
    pixels(await createImageBitmap(src,{imageOrientation:'flipY'}));
    pixels(await createImageBitmap(paint.getImageData(0,0,3,2),{imageOrientation:'flipY'}));
    pixels(await createImageBitmap(src,{imageOrientation:'from-image'}));`,
    true
  );
  run(
    "ImageBitmapOptions.resizeQuality",
    src +
      `
    for(const quality of ['pixelated','low','medium','high'] as const){
      const b=await createImageBitmap(src,{resizeHeight:6,resizeQuality:quality});
      const view=new OffscreenCanvas(b.width,b.height).getContext('2d')!;
      view.drawImage(b,0,0);const rgba=view.getImageData(3,2,1,1).data;
      print(rgba[0]===255,rgba[2]>0,rgba[3]);b.close();
    }
    try{await createImageBitmap(src,{resizeQuality:'coarse' as ResizeQuality});print('accepted')}
    catch(e){print((e as Error).name)}`,
    true
  );
}

function textMetrics(p: Probes) {
  const { run } = browserProbes(p);
  const text = `const c=document.createElement('canvas').getContext('2d')!;c.font='32px sans-serif';
    function measure(){return c.measureText('Hg');}
    function near(x:number,y:number){return Math.abs(x-y)<0.001;}`;
  for (const side of ["Left", "Right"]) {
    const key = `actualBoundingBox${side}`;
    const sign = side === "Left" ? "+" : "-";
    run(
      `TextMetrics.${key}`,
      text +
        `
      const start=measure(),w=start.width;
      print(c.measureText('').${key}===0,start.actualBoundingBoxLeft+start.actualBoundingBoxRight>0);
      c.textAlign='center';print(near(measure().${key},start.${key}${sign}w/2));
      c.textAlign='right';print(near(measure().${key},start.${key}${sign}w));
      c.textAlign='left';print(near(measure().${key},start.${key}));`
    );
  }
  for (const side of ["Ascent", "Descent"]) {
    const key = `fontBoundingBox${side}`;
    const sign = side === "Ascent" ? "+" : "-";
    run(
      `TextMetrics.${key}`,
      text +
        `
      const m=measure();print(m.${key}>0,c.measureText('').${key}===m.${key});
      c.textBaseline='top';const top=measure();
      print(near(top.${key},m.${key}${sign}top.alphabeticBaseline));
      c.textBaseline='alphabetic';c.font='64px sans-serif';print(measure().${key}>m.${key});`
    );
  }
  run(
    "TextMetrics.alphabeticBaseline",
    text +
      `
    const m=measure();print(m.alphabeticBaseline);
    c.textBaseline='top';const top=measure();
    c.textBaseline='middle';const mid=measure();
    c.textBaseline='bottom';const bottom=measure();
    print(top.alphabeticBaseline<0,bottom.alphabeticBaseline>0,near(bottom.alphabeticBaseline-top.alphabeticBaseline,32),near(mid.alphabeticBaseline-top.alphabeticBaseline,16));
    print(near(top.actualBoundingBoxAscent-m.actualBoundingBoxAscent,top.alphabeticBaseline),near(m.actualBoundingBoxDescent-bottom.actualBoundingBoxDescent,bottom.alphabeticBaseline));
    function firstInk(y:number){
      c.clearRect(0,0,80,80);c.fillText('Hg',8,y);
      const pixels=c.getImageData(0,0,80,80).data;
      return Math.floor(pixels.findIndex((v,i)=>i%4===3&&v>0)/320);
    }
    const row=firstInk(48);c.textBaseline='top';
    print(row>0,firstInk(16)===row);`
  );
  for (const baseline of ["hanging", "ideographic"]) {
    const key = `${baseline}Baseline`;
    run(
      `TextMetrics.${key}`,
      text +
        `
      const m=measure();print(m.${key}${baseline === "hanging" ? ">" : "<"}0);
      c.textBaseline='${baseline}';const shifted=measure();
      print(shifted.${key}===0,near(shifted.alphabeticBaseline,-m.${key}),near(shifted.actualBoundingBoxAscent+m.${key},m.actualBoundingBoxAscent));
      c.textBaseline='middle';const mid=measure();print(near(mid.${key}-mid.alphabeticBaseline,m.${key}));`
    );
  }
}
