import { verify } from "./api.ts";

const png = `blob.arrayBuffer().then(buffer=>{const data=new Uint8Array(buffer);print(blob.type==='image/png' && data[0]===137 && data[1]===80 && data[2]===78 && data[3]===71 && data[19]===7 && data[23]===5);});`;
verify(
  ["HTMLCanvasElement.toBlob(callback, type, quality)", "callback/BlobCallback"],
  `const a=document.createElement('canvas');a.width=7;a.height=5;a.getContext('2d').fillRect(0,0,3,1);let sync=true;a.toBlob(blob=>{if(sync || !blob){print(false);return;}${png}},'image/png',0.75);a.width=12;sync=false;`
);
verify(
  ["OffscreenCanvas.convertToBlob(options)", "dictionary/ImageEncodeOptions"],
  `const a=new OffscreenCanvas(7,5);a.getContext('2d').fillRect(0,0,3,1);a.convertToBlob({type:'image/png',quality:0.7}).then(blob=>{${png}});a.width=12;`
);
verify(
  ["HTMLCanvasElement.transferControlToOffscreen()"],
  `const a=document.createElement('canvas');a.width=7;a.height=5;const b=a.transferControlToOffscreen();const c=b.getContext('2d');c.fillStyle='red';c.fillRect(0,0,1,1);let errors=0;try{a.getContext('2d');}catch(e){if(e instanceof DOMException && e.name==='InvalidStateError')errors++;}try{a.transferControlToOffscreen();}catch(e){if(e instanceof DOMException && e.name==='InvalidStateError')errors++;}print(errors===2 && c.canvas===b && b.width===7 && b.height===5 && c.getImageData(0,0,1,1).data[0]===255);`
);
verify(
  ["OffscreenCanvas.oncontextlost", "OffscreenCanvas.oncontextrestored"],
  `const a=new OffscreenCanvas(2,2);let log='';a.oncontextlost=e=>{log+=e.type;};a.oncontextrestored=e=>{log+=e.type;};a.dispatchEvent(new Event('contextlost'));a.dispatchEvent(new Event('contextrestored'));a.oncontextlost=null;a.dispatchEvent(new Event('contextlost'));print(log==='contextlostcontextrestored');`
);
verify(
  [
    "dict-member/CanvasRenderingContext2DSettings.willReadFrequently",
    "dict-member/CanvasRenderingContext2DSettings.desynchronized",
    "dict-member/CanvasRenderingContext2DSettings.colorSpace",
    "dict-member/CanvasRenderingContext2DSettings.colorType",
    "enum/CanvasColorType",
    "enum-value/CanvasColorType.unorm8"
  ],
  `const a=document.createElement('canvas');const c=a.getContext('2d',{willReadFrequently:true,desynchronized:false,colorSpace:'srgb',colorType:'unorm8'});const s=c.getContextAttributes();print(s.willReadFrequently===true && s.desynchronized===false && s.colorSpace==='srgb' && s.colorType==='unorm8' && a.getContext('2d',{willReadFrequently:false}).getContextAttributes().willReadFrequently);`
);
for (const format of ["rgba-unorm8", "rgba-float16"]) {
  verify(
    [
      ...(format === "rgba-unorm8"
        ? [
            "dictionary/ImageDataSettings",
            "dict-member/ImageDataSettings.pixelFormat",
            "ImageData.pixelFormat",
            "enum/ImageDataPixelFormat"
          ]
        : []),
      "enum-value/ImageDataPixelFormat." + format
    ],
    `const a=new ImageData(3,2,{pixelFormat:'${format}'});a.data[0]=0.5;print(a.pixelFormat==='${format}' && a.data.length===24 && a.data.byteLength===${format === "rgba-float16" ? 48 : 24} && a.data[0]===${format === "rgba-float16" ? 0.5 : 0});`
  );
}
for (const space of ["srgb", "display-p3", "srgb-linear", "display-p3-linear"]) {
  verify(
    [
      ...(space === "srgb"
        ? ["dict-member/ImageDataSettings.colorSpace", "enum/PredefinedColorSpace"]
        : []),
      "enum-value/PredefinedColorSpace." + space
    ],
    `const a=new ImageData(2,1,{colorSpace:'${space}'});const b=new ImageData(a.data,2,1,{colorSpace:'${space}'});print(a.colorSpace==='${space}' && b.colorSpace===a.colorSpace && b.data===a.data);`
  );
}

verify(
  [
    "dict-member/CanvasRenderingContext2DSettings.toneMapping",
    "dictionary/CanvasToneMapping",
    "dict-member/CanvasToneMapping.mode",
    "enum/CanvasToneMappingMode",
    "enum-value/CanvasToneMappingMode.standard",
    "enum-value/CanvasToneMappingMode.extended"
  ],
  `const a=document.createElement('canvas');let rejected=false;try{a.getContext('2d',{toneMapping:{mode:'invalid'}});}catch(e){rejected=e instanceof TypeError;}const c=a.getContext('2d',{toneMapping:{mode:'extended'}});const state=c.getContextAttributes();const before=state.toneMapping.mode;state.toneMapping.mode='standard';const b=document.createElement('canvas').getContext('2d',{toneMapping:{mode:'standard'}});print(rejected && before==='extended' && c.getContextAttributes().toneMapping.mode==='extended' && b.getContextAttributes().toneMapping.mode==='standard');`
);
