import { programs, verify } from "./api.ts";

function draw(features: string[], body: string) {
  programs.push({
    features: features.map((f) => `DOM ${f}`),
    body: `const canvas=document.createElement("canvas");
  const c=canvas.getContext("2d");\n${body}`,
    expected: "true"
  });
}

// Use a different starting value even for the default enum member. An
// ignored write, an expando or a broken state stack then fails the probe.
function choices(
  owner: string,
  property: string,
  type: string,
  words: string,
  indexed = true
) {
  const values = words.split(" ");
  for (const [index, value] of values.entries()) {
    const before = values[(index + 1) % values.length];
    draw(
      [
        ...(index === 0 ? [`attribute/${owner}.${property}`, `enum/${type}`] : []),
        ...(indexed ? [`enum-value/${type}.${value}`] : [])
      ],
      `c.${property}="${before}";
 c.save(); c.${property}="${value}"; c.${property}="invalid";
 const retained=c.${property}==="${value}";
 c.restore(); print(retained && c.${property}==="${before}");`
    );
    if (!indexed) {
      break;
    }
  }
}

const text = "CanvasTextDrawingStyles";
choices(text, "direction", "CanvasDirection", "inherit ltr rtl");
choices(text, "fontKerning", "CanvasFontKerning", "auto none normal");
choices(
  text,
  "fontStretch",
  "CanvasFontStretch",
  "condensed expanded extra-condensed extra-expanded normal semi-condensed semi-expanded ultra-condensed ultra-expanded"
);
choices(
  text,
  "fontVariantCaps",
  "CanvasFontVariantCaps",
  "all-petite-caps all-small-caps normal petite-caps small-caps titling-caps unicase"
);
choices(
  text,
  "textRendering",
  "CanvasTextRendering",
  "auto geometricPrecision optimizeLegibility optimizeSpeed"
);
choices(text, "textAlign", "CanvasTextAlign", "center end left right start");
choices(
  text,
  "textBaseline",
  "CanvasTextBaseline",
  "alphabetic bottom hanging ideographic middle top"
);
choices("CanvasPathDrawingStyles", "lineCap", "CanvasLineCap", "round square", false);
choices("CanvasPathDrawingStyles", "lineJoin", "CanvasLineJoin", "bevel round", false);
choices(
  "CanvasImageSmoothing",
  "imageSmoothingQuality",
  "ImageSmoothingQuality",
  "high low medium"
);

draw(
  [
    "interface/CanvasState",
    "method/CanvasState.save()",
    "method/CanvasState.restore()",
    "method/CanvasState.reset()",
    "method/CanvasState.isContextLost()",
    "interface/CanvasCompositing",
    "attribute/CanvasCompositing.globalAlpha",
    "attribute/CanvasCompositing.globalCompositeOperation"
  ],
  `
 c.globalAlpha=0.5; c.globalCompositeOperation="copy"; c.save();
 c.globalAlpha=0.25;c.globalCompositeOperation="xor";c.restore();
 const restored=c.globalAlpha===0.5 && c.globalCompositeOperation==="copy";
 c.reset(); print(restored && c.globalAlpha===1 && c.globalCompositeOperation==="source-over" && !c.isContextLost());`
);
draw(
  [
    "interface/CanvasTextDrawingStyles",
    "attribute/CanvasTextDrawingStyles.font",
    "interface/CanvasText",
    "method/CanvasText.measureText(text)",
    "interface/TextMetrics",
    "attribute/TextMetrics.width",
    "attribute/TextMetrics.actualBoundingBoxLeft",
    "attribute/TextMetrics.actualBoundingBoxRight"
  ],
  `
 c.font="20px sans-serif";c.textAlign="start";c.direction="ltr";
 const a=c.measureText("Hello");c.direction="rtl";const b=c.measureText("Hello");
 print(c.font==="20px sans-serif" && a.width>0 && a.width===b.width && Math.abs(b.actualBoundingBoxLeft-a.actualBoundingBoxLeft-a.width)<0.01 && Math.abs(a.actualBoundingBoxRight-b.actualBoundingBoxRight-b.width)<0.01);`
);
draw(
  [
    "interface/CanvasImageSmoothing",
    "attribute/CanvasImageSmoothing.imageSmoothingEnabled"
  ],
  `c.imageSmoothingEnabled=false;c.save();c.imageSmoothingEnabled=true; c.restore();print(!c.imageSmoothingEnabled);`
);
draw(
  [
    "interface/CanvasPathDrawingStyles",
    "attribute/CanvasPathDrawingStyles.lineDashOffset",
    "method/CanvasPathDrawingStyles.getLineDash()",
    "method/CanvasPathDrawingStyles.setLineDash(segments)"
  ],
  `c.setLineDash([1,2,3]);c.lineDashOffset=2;const a=c.getLineDash();a[0]=5;print(c.getLineDash().join(",")==="1,2,3,1,2,3" && c.lineDashOffset===2);`
);
for (const property of ["lineWidth", "miterLimit"]) {
  draw(
    [`attribute/CanvasPathDrawingStyles.${property}`],
    `c.${property}=3;c.${property}=-1;print(c.${property}===3);`
  );
}
verify(
  [
    "CanvasTextDrawingStyles.lang",
    "CanvasTextDrawingStyles.letterSpacing",
    "CanvasTextDrawingStyles.wordSpacing",
    "TextMetrics.emHeightAscent",
    "TextMetrics.emHeightDescent"
  ],
  `const c=document.createElement('canvas').getContext('2d');c.font='20px sans-serif';const initial=c.lang==='inherit' && c.wordSpacing==='0px' && c.letterSpacing==='0px';const m=c.measureText('A B');c.save();c.lang='es';c.letterSpacing='2px';c.wordSpacing='5px';const n=c.measureText('A B');const ok=c.lang==='es' && c.letterSpacing==='2px' && c.wordSpacing==='5px' && Math.abs(n.width-m.width-11)<0.1;c.restore();c.textBaseline='middle';const q=c.measureText('A B');print(initial && ok && c.lang==='inherit' && m.emHeightAscent>m.emHeightDescent && Math.abs(m.emHeightAscent+m.emHeightDescent-20)<0.1 && Math.abs(q.emHeightAscent-10)<0.1 && Math.abs(q.emHeightDescent-10)<0.1 && q.width===m.width);`
);
verify(
  ["CanvasShadowStyles.shadowBlur"],
  `const c=document.createElement('canvas').getContext('2d');c.shadowColor='black';c.shadowBlur=5;c.shadowBlur=-1;c.shadowOffsetX=15;c.fillRect(5,5,8,8);const near=c.getImageData(19,8,1,1).data[3];const far=c.getImageData(10,20,1,1).data[3];print(c.shadowBlur===5 && near>far && near<200 && far<5);`
);
