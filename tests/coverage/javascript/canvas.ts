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
