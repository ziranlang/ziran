import { verify } from "./api.ts";

const src = `const s=document.createElement('canvas');s.width=2;s.height=2;const c=s.getContext('2d');c.fillStyle='red';c.fillRect(0,0,2,1);c.fillStyle='blue';c.fillRect(0,1,2,1);`;
verify(
  [
    "WindowOrWorkerGlobalScope.createImageBitmap(image, options)",
    "typedef/ImageBitmapSource",
    "dictionary/ImageBitmapOptions",
    "dict-member/ImageBitmapOptions.imageOrientation",
    "enum/ImageOrientation",
    "enum-value/ImageOrientation.flipY",
    "enum-value/ImageOrientation.from-image"
  ],
  src +
    `createImageBitmap(s,{imageOrientation:'flipY'}).then(a=>createImageBitmap(a,{imageOrientation:'from-image'}).then(b=>{c.drawImage(b,0,0);print(c.getImageData(0,0,1,2).data.join(',')==='0,0,255,255,255,0,0,255');}));`
);
for (const quality of ["pixelated", "low", "medium", "high"]) {
  verify(
    [
      ...(quality === "pixelated"
        ? [
            "dict-member/ImageBitmapOptions.resizeHeight",
            "dict-member/ImageBitmapOptions.resizeWidth",
            "dict-member/ImageBitmapOptions.resizeQuality",
            "enum/ResizeQuality"
          ]
        : []),
      "enum-value/ResizeQuality." + quality
    ],
    src +
      `createImageBitmap(s,{resizeWidth:4,resizeHeight:6,resizeQuality:'${quality}'}).then(b=>{s.width=4;s.height=6;c.drawImage(b,0,0);const pixels=c.getImageData(0,0,4,6).data;print(b.width===4 && b.height===6 && pixels[0]===255 && pixels[94]===255 && pixels[95]===255 ${quality === "pixelated" ? "&& pixels[32]===255 && pixels[50]===255" : ""});});`
  );
}
for (const [key, kind, values] of [
  ["colorSpaceConversion", "ColorSpaceConversion", ["default", "none"]],
  ["premultiplyAlpha", "PremultiplyAlpha", ["default", "premultiply", "none"]]
] as const) {
  verify(
    [
      "dict-member/ImageBitmapOptions." + key,
      "enum/" + kind,
      ...values.map((value) => "enum-value/" + kind + "." + value)
    ],
    src +
      `createImageBitmap(s,{${key}:'bogus'}).catch(e=>{const bad=e.name==='TypeError';const options=${JSON.stringify(values)};Promise.all(options.map(v=>createImageBitmap(s,{${key}:v}))).then(bitmaps=>print(bad && bitmaps.length===options.length && bitmaps.every(b=>{c.clearRect(0,0,2,2);c.drawImage(b,0,0);return c.getImageData(0,0,1,1).data.join(',')==='255,0,0,255';})));});`
  );
}
for (const path of [false, true]) {
  verify(
    path
      ? ["CanvasUserInterface.drawFocusIfNeeded(path, element)"]
      : [
          "interface/CanvasUserInterface",
          "CanvasUserInterface.drawFocusIfNeeded(element)"
        ],
    `const s=document.createElement('canvas');const b=document.createElement('button');s.append(b);document.body.append(s);const c=s.getContext('2d');const p=${path ? "new Path2D()" : "c"};p.rect(10,10,30,30);const draw=()=>{c.drawFocusIfNeeded(${path ? "p," : ""}b);return c.getImageData(0,0,50,50).data.some(x=>x!==0);};const before=draw();b.focus();print(!before && draw());`
  );
}

// WHATWG #the-imagebitmaprenderingcontext-interface specifies source-over
// compositing on opaque black with alpha:false. Chromium currently preserves
// the transferred alpha channel in drawImage instead.
verify(
  [
    "dictionary/ImageBitmapRenderingContextSettings",
    "dict-member/ImageBitmapRenderingContextSettings.alpha"
  ],
  `const source=document.createElement('canvas');source.width=1;source.height=1;const c=source.getContext('2d');c.fillStyle='rgba(255,0,0,0.5)';c.fillRect(0,0,1,1);const read=document.createElement('canvas').getContext('2d');const pixel=(alpha=true)=>{const a=document.createElement('canvas');a.width=1;a.height=1;const ctx=a.getContext('bitmaprenderer',{alpha});return createImageBitmap(source).then(b=>{ctx.transferFromImageBitmap(b);read.clearRect(0,0,1,1);read.drawImage(a,0,0);return read.getImageData(0,0,1,1).data;});};pixel(true).then(a=>pixel(false).then(b=>print(a[0]===255 && a[3]===128 && b[0]===128 && b[1]===0 && b[2]===0 && b[3]===255)));`
);
