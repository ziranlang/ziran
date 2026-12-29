import { verify } from "./api.ts";

function draw(ids: string[], code: string) {
  verify(
    ids,
    `const s=document.createElement('canvas');s.width=24;s.height=24;const c=s.getContext('2d');\n${code}`
  );
}

draw(
  [
    "interface/CanvasRenderingContext2D",
    "CanvasRenderingContext2D.canvas",
    "HTMLCanvasElement.getContext(contextId, options)"
  ],
  `print(c.canvas===s && s.getContext('2d',{alpha:false})===c && s.getContext('bitmaprenderer')===null);`
);
verify(
  [
    "interface/CanvasSettings",
    "dictionary/CanvasRenderingContext2DSettings",
    "dict-member/CanvasRenderingContext2DSettings.alpha",
    "CanvasSettings.getContextAttributes()"
  ],
  `const s=document.createElement('canvas');const c=s.getContext('2d',{alpha:false});c.clearRect(0,0,2,2);print(!c.getContextAttributes().alpha && c.getImageData(0,0,1,1).data[3]===255);`
);
draw(
  [
    "interface/CanvasRect",
    "interface/CanvasFillStrokeStyles",
    "CanvasFillStrokeStyles.fillStyle",
    "CanvasFillStrokeStyles.strokeStyle",
    "CanvasRect.fillRect(x, y, w, h)",
    "CanvasRect.strokeRect(x, y, w, h)",
    "CanvasRect.clearRect(x, y, w, h)"
  ],
  `c.fillStyle='red';c.fillRect(0,0,8,8);c.strokeStyle='blue';c.lineWidth=2;c.strokeRect(1,1,6,6);c.clearRect(4,4,1,1);print(c.getImageData(1,1,1,1).data.join(',')==='0,0,255,255' && c.getImageData(3,3,2,2).data[0]===255 && c.getImageData(4,4,1,1).data[3]===0);`
);
draw(
  [
    "interface/CanvasTransform",
    "CanvasTransform.getTransform()",
    "CanvasTransform.translate(x, y)",
    "CanvasTransform.rotate(angle)",
    "CanvasTransform.scale(x, y)",
    "CanvasTransform.resetTransform()"
  ],
  `c.translate(3,4);c.rotate(Math.PI/2);c.scale(2,3);const m=c.getTransform();c.resetTransform();const n=c.getTransform();print(Math.abs(m.a)<0.001 && m.b===2 && m.c===-3 && m.e===3 && m.f===4 && n.a===1 && n.b===0 && n.e===0);`
);
draw(
  [
    "CanvasTransform.setTransform(a, b, c, d, e, f)",
    "CanvasTransform.transform(a, b, c, d, e, f)"
  ],
  `c.scale(4,4);c.setTransform(2,0,0,3,1,2);c.transform(1,0,0,1,3,5);const m=c.getTransform();print(m.a===2 && m.d===3 && m.e===7 && m.f===17);`
);
draw(
  ["CanvasTransform.setTransform(transform)"],
  `c.scale(4,4);c.setTransform({a:2,m22:3,e:5});const m=c.getTransform();let error='';try{c.setTransform({a:1,m11:2});}catch(e){error=String(e);}print(m.a===2 && m.d===3 && m.e===5 && error.includes('TypeError') && c.getTransform().a===2);`
);
for (const external of [false, true]) {
  const p = external ? "p" : "c";
  const arg = external ? "p," : "";
  const opt = external ? "path, " : "";
  const start =
    (external ? "const p=new Path2D();" : "c.beginPath();") +
    `${p}.rect(0,0,20,20);${p}.rect(5,5,10,10);`;
  draw(
    [
      `CanvasDrawPath.isPointInPath(${opt}x, y, fillRule)`,
      `CanvasDrawPath.isPointInStroke(${opt}x, y)`,
      ...(external
        ? []
        : [
            "interface/CanvasDrawPath",
            "CanvasDrawPath.beginPath()",
            "CanvasPath.rect(x, y, w, h)",
            "enum/CanvasFillRule",
            "enum-value/CanvasFillRule.evenodd",
            "enum-value/CanvasFillRule.nonzero"
          ])
    ],
    `c.rect(21,21,2,2);${start}print(c.isPointInPath(${arg}10,10,'nonzero') && !c.isPointInPath(${arg}10,10,'evenodd') && !c.isPointInPath(${arg}22,22,'nonzero') && c.isPointInStroke(${arg}5,8) && !c.isPointInStroke(${arg}10,10));`
  );
  for (const method of ["fill", "clip"]) {
    draw(
      [`CanvasDrawPath.${method}(${opt}fillRule)`],
      start +
        `c.${method}(${arg}'evenodd');${method === "clip" ? "c.fillRect(0,0,24,24);" : ""}print(c.getImageData(2,2,1,1).data[3]===255 && c.getImageData(10,10,1,1).data[3]===0 && c.getImageData(22,22,1,1).data[3]===0);`
    );
  }
  draw(
    [`CanvasDrawPath.stroke(${external ? "path" : ""})`],
    start +
      `c.lineWidth=2;c.stroke(${external ? "p" : ""});print(c.getImageData(5,8,1,1).data[3]===255 && c.getImageData(10,10,1,1).data[3]===0);`
  );
}
draw(
  [
    "interface/CanvasPath",
    "CanvasPath.moveTo(x, y)",
    "CanvasPath.lineTo(x, y)",
    "CanvasPath.closePath()"
  ],
  `c.moveTo(1,1);c.lineTo(19,1);c.lineTo(19,19);const open=c.isPointInStroke(10,10);c.closePath();print(!open && c.isPointInStroke(10,10) && c.isPointInStroke(19,12) && c.isPointInStroke(10,1));`
);
draw(
  [
    "interface/Path2D",
    "constructor/Path2D.Path2D(path)",
    "Path2D.addPath(path, transform)"
  ],
  `const a=new Path2D('M1 1H5V5H1Z');const p=new Path2D(a);p.addPath(a,{e:10});print(c.isPointInPath(p,2,2) && c.isPointInPath(p,12,2) && !c.isPointInPath(a,12,2));`
);
for (const [signature, body] of [
  [
    "arc(x, y, radius, startAngle, endAngle, counterclockwise)",
    "c.arc(10,10,6,0,Math.PI,true);print(c.isPointInPath(10,7) && !c.isPointInPath(10,13));"
  ],
  [
    "ellipse(x, y, radiusX, radiusY, rotation, startAngle, endAngle, counterclockwise)",
    "c.ellipse(10,10,8,3,Math.PI/2,0,Math.PI*2,false);print(c.isPointInPath(10,16) && !c.isPointInPath(16,10));"
  ],
  [
    "roundRect(x, y, w, h, radii)",
    "c.roundRect(0,0,20,20,[8,0]);print(!c.isPointInPath(1,1) && c.isPointInPath(19,1) && !c.isPointInPath(19,19));"
  ],
  [
    "arcTo(x1, y1, x2, y2, radius)",
    "c.moveTo(0,0);c.arcTo(10,0,10,10,10);print(c.isPointInStroke(7,3) && !c.isPointInStroke(10,0));"
  ],
  [
    "quadraticCurveTo(cpx, cpy, x, y)",
    "c.moveTo(0,0);c.quadraticCurveTo(10,20,20,0);print(c.isPointInStroke(10,10) && !c.isPointInStroke(10,0));"
  ],
  [
    "bezierCurveTo(cp1x, cp1y, cp2x, cp2y, x, y)",
    "c.moveTo(0,0);c.bezierCurveTo(0,20,20,20,20,0);print(c.isPointInStroke(10,15) && !c.isPointInStroke(10,10));"
  ]
]) {
  draw(["CanvasPath." + signature], body);
}
draw(
  [
    "interface/CanvasImageData",
    "CanvasImageData.createImageData(sw, sh, settings)",
    "CanvasImageData.createImageData(imageData)",
    "CanvasImageData.putImageData(imageData, dx, dy)",
    "CanvasImageData.getImageData(sx, sy, sw, sh, settings)"
  ],
  `const a=c.createImageData(2,3);a.data.set([255,0,0,255]);const b=c.createImageData(a);c.translate(10,0);c.putImageData(a,1,2);const d=c.getImageData(1,2,1,1);print(d.data.join(',')==='255,0,0,255' && b.width===2 && b.height===3 && b.data[3]===0 && b.data!==a.data);`
);
draw(
  [
    "CanvasImageData.putImageData(imageData, dx, dy, dirtyX, dirtyY, dirtyWidth, dirtyHeight)"
  ],
  `const a=c.createImageData(3,3);a.data.fill(255);c.putImageData(a,1,1,1,1,1,1);print(c.getImageData(1,2,3,1).data.join(',')==='0,0,0,0,255,255,255,255,0,0,0,0');`
);
verify(
  [
    "constructor/ImageData.new ImageData(sw, sh, settings)",
    "interface/ImageData",
    "ImageData.width",
    "ImageData.height",
    "ImageData.data",
    "ImageData.colorSpace"
  ],
  `const a=new ImageData(3,2);a.data[0]=300;print(a.width===3 && a.height===2 && a.colorSpace==='srgb' && a.data.length===24 && a.data[0]===255 && a.data[23]===0);`
);
verify(
  [
    "constructor/ImageData.new ImageData(data, sw, sh, settings)",
    "typedef/ImageDataArray"
  ],
  `const bytes=new Uint8ClampedArray(24);const a=new ImageData(bytes,2);bytes[3]=157;print(a.height===3 && a.data===bytes && a.data[3]===157);`
);
const off = `const a=new OffscreenCanvas(4,3);const g=a.getContext('2d');g.fillStyle='blue';g.fillRect(0,0,2,2);`;
verify(
  [
    "interface/OffscreenCanvas",
    "interface/OffscreenCanvasRenderingContext2D",
    "constructor/OffscreenCanvas.new OffscreenCanvas(width, height)",
    "OffscreenCanvas.width",
    "OffscreenCanvas.height",
    "OffscreenCanvas.getContext(contextId, options)",
    "typedef/OffscreenRenderingContext",
    "enum/OffscreenRenderingContextId"
  ],
  off +
    `const drawn=g.getImageData(1,1,1,1).data[2]===255;a.width=8;a.height=5;print(drawn && a.width===8 && a.height===5 && g.canvas===a && a.getContext('2d')===g && g.getImageData(1,1,1,1).data[3]===0);`
);
verify(
  [
    "interface/ImageBitmap",
    "ImageBitmap.width",
    "ImageBitmap.height",
    "OffscreenCanvas.transferToImageBitmap()",
    "ImageBitmap.close()"
  ],
  off +
    `const b=a.transferToImageBitmap();const moved=b.width===4 && b.height===3 && g.getImageData(0,0,1,1).data[3]===0;b.close();print(moved && b.width===0 && b.height===0);`
);
draw(
  [
    "interface/CanvasDrawImage",
    "typedef/CanvasImageSource",
    "CanvasDrawImage.drawImage()"
  ],
  off +
    `c.imageSmoothingEnabled=false;c.drawImage(a,0,0,2,2,3,4,10,10);print(c.getImageData(12,13,1,1).data.join(',')==='0,0,255,255' && c.getImageData(13,13,1,1).data[3]===0);`
);
verify(
  [
    "interface/ImageBitmapRenderingContext",
    "ImageBitmapRenderingContext.canvas",
    "ImageBitmapRenderingContext.transferFromImageBitmap(bitmap)",
    "typedef/RenderingContext"
  ],
  off +
    `const b=a.transferToImageBitmap();const s=document.createElement('canvas');const c=s.getContext('bitmaprenderer');c.transferFromImageBitmap(b);const t=new OffscreenCanvas(4,3).getContext('2d');t.drawImage(s,0,0);print(c.canvas===s && b.width===0 && t.getImageData(1,1,1,1).data[2]===255);`
);
draw(
  ["HTMLCanvasElement.toDataURL(type, quality)"],
  `c.fillRect(0,0,5,5);const png=s.toDataURL('image/png');s.width=0;print(png.startsWith('data:image/png;base64,iVBORw0KGgo') && s.toDataURL()==='data:,');`
);
for (const mode of ["fillText", "strokeText"]) {
  draw(
    [`CanvasText.${mode}(text, x, y, maxWidth)`],
    `c.font='14px sans-serif';c.${mode}('MMMM',1,16,12);print(c.getImageData(0,0,14,24).data.some(x=>x>0) && !c.getImageData(16,0,8,24).data.some(x=>x>0));`
  );
}
draw(
  [
    "TextMetrics.actualBoundingBoxAscent",
    "TextMetrics.actualBoundingBoxDescent",
    "TextMetrics.fontBoundingBoxAscent",
    "TextMetrics.fontBoundingBoxDescent",
    "TextMetrics.alphabeticBaseline",
    "TextMetrics.hangingBaseline",
    "TextMetrics.ideographicBaseline"
  ],
  `c.font='24px sans-serif';const m=c.measureText('Hg');c.textBaseline='top';const t=c.measureText('Hg');print(m.actualBoundingBoxAscent>0 && m.actualBoundingBoxDescent>0 && m.fontBoundingBoxAscent>0 && m.fontBoundingBoxDescent>0 && m.alphabeticBaseline===0 && m.hangingBaseline>0 && m.ideographicBaseline<0 && t.actualBoundingBoxAscent<m.actualBoundingBoxAscent && t.fontBoundingBoxDescent>m.fontBoundingBoxDescent);`
);
draw(
  ["interface/CanvasFilters", "CanvasFilters.filter"],
  `c.filter='invert(100%)';c.fillStyle='red';c.fillRect(0,0,2,2);c.filter='none';c.fillRect(2,0,2,2);print(c.getImageData(1,1,2,1).data.join(',')==='0,255,255,255,255,0,0,255');`
);
draw(
  [
    "interface/CanvasShadowStyles",
    "CanvasShadowStyles.shadowColor",
    "CanvasShadowStyles.shadowOffsetX",
    "CanvasShadowStyles.shadowOffsetY"
  ],
  `c.shadowColor='red';c.shadowOffsetX=5;c.shadowOffsetY=8;c.fillRect(0,0,3,3);print(c.getImageData(6,9,1,1).data.join(',')==='255,0,0,255' && c.getImageData(1,9,1,1).data[3]===0);`
);
