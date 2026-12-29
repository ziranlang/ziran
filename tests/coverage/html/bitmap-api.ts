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
