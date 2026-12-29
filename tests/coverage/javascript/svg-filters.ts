import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

type Browser = ReturnType<typeof browserProbes>;

export function svgFilters(p: Probes) {
  const browser = browserProbes(p);
  filterValues(browser);
  svgAttributes(browser);
  svgInterfaces(browser);
}

const create = (tag: string) =>
  `const e=document.createElementNS('http://www.w3.org/2000/svg','${tag}');`;

function filterValues({ run }: Browser) {
  const constants = (owner: string, prefix: string, names: string) => {
    for (const tail of names.split(" ")) {
      const key = prefix + "_" + tail;
      run(
        `${owner}.${key}`,
        `const c=${owner};const p=c.prototype;const d=Object.getOwnPropertyDescriptor(c,'${key}')!;const a=Object.getOwnPropertyDescriptor(p,'${key}')!;print(c.${key},p.${key},d.enumerable,d.writable,d.configurable,a.enumerable,a.writable,a.configurable,Reflect.set(c,'${key}',-1),Reflect.set(p,'${key}',-1));`
      );
    }
  };
  constants(
    "SVGFEBlendElement",
    "SVG_FEBLEND_MODE",
    "UNKNOWN NORMAL MULTIPLY SCREEN DARKEN LIGHTEN OVERLAY COLOR_DODGE COLOR_BURN HARD_LIGHT SOFT_LIGHT DIFFERENCE EXCLUSION HUE SATURATION COLOR LUMINOSITY"
  );
  constants(
    "SVGComponentTransferFunctionElement",
    "SVG_FECOMPONENTTRANSFER_TYPE",
    "UNKNOWN IDENTITY TABLE DISCRETE LINEAR GAMMA"
  );
  constants(
    "SVGFEColorMatrixElement",
    "SVG_FECOLORMATRIX_TYPE",
    "UNKNOWN MATRIX SATURATE HUEROTATE LUMINANCETOALPHA"
  );
  constants(
    "SVGFECompositeElement",
    "SVG_FECOMPOSITE_OPERATOR",
    "UNKNOWN OVER IN OUT ATOP XOR ARITHMETIC"
  );
  constants(
    "SVGFEConvolveMatrixElement",
    "SVG_EDGEMODE",
    "UNKNOWN DUPLICATE WRAP NONE"
  );
  constants("SVGFEDisplacementMapElement", "SVG_CHANNEL", "UNKNOWN R G B A");
  constants(
    "SVGFEMorphologyElement",
    "SVG_MORPHOLOGY_OPERATOR",
    "UNKNOWN ERODE DILATE"
  );
  constants("SVGFETurbulenceElement", "SVG_STITCHTYPE", "UNKNOWN STITCH NOSTITCH");
  constants(
    "SVGFETurbulenceElement",
    "SVG_TURBULENCE_TYPE",
    "UNKNOWN FRACTALNOISE TURBULENCE"
  );
  constants("SVGGradientElement", "SVG_SPREADMETHOD", "UNKNOWN PAD REFLECT REPEAT");
  constants(
    "SVGMarkerElement",
    "SVG_MARKERUNITS",
    "UNKNOWN USERSPACEONUSE STROKEWIDTH"
  );
  constants("SVGMarkerElement", "SVG_MARKER_ORIENT", "UNKNOWN AUTO ANGLE");
  constants(
    "SVGTextContentElement",
    "LENGTHADJUST",
    "UNKNOWN SPACING SPACINGANDGLYPHS"
  );
  constants("SVGTextPathElement", "TEXTPATH_METHODTYPE", "UNKNOWN ALIGN STRETCH");
  constants("SVGTextPathElement", "TEXTPATH_SPACINGTYPE", "UNKNOWN AUTO EXACT");
  constants(
    "SVGUnitTypes",
    "SVG_UNIT_TYPE",
    "UNKNOWN USERSPACEONUSE OBJECTBOUNDINGBOX"
  );
  // feFuncA inherits its transfer properties from the shared interface.
  const owner = (tag: string) =>
    tag === "feFuncA"
      ? "SVGComponentTransferFunctionElement"
      : "SVGFE" + tag.slice(2) + "Element";
  for (const tag of "feBlend feColorMatrix feComponentTransfer feComposite feConvolveMatrix feDiffuseLighting feDisplacementMap feDropShadow feGaussianBlur feMergeNode feMorphology feOffset feSpecularLighting feTile".split(
    " "
  )) {
    for (const key of [
      "in1",
      ...(["feBlend", "feComposite", "feDisplacementMap"].includes(tag) ? ["in2"] : [])
    ]) {
      const attr = key === "in1" ? "in" : "in2";
      run(
        owner(tag) + "." + key,
        create(tag) +
          `const a=e.${key};e.setAttribute('${attr}','SourceAlpha');print(a===e.${key},a.baseVal,a.animVal);a.baseVal='layer';print(e.getAttribute('${attr}'),a.animVal);e.removeAttribute('${attr}');print(a.baseVal==='',a.animVal==='');`
      );
    }
  }
  for (const [tag, names] of Object.entries({
    feFuncA: "amplitude exponent intercept offset slope",
    feComposite: "k1 k2 k3 k4",
    feConvolveMatrix: "bias divisor targetX targetY",
    feDiffuseLighting: "diffuseConstant surfaceScale",
    feDisplacementMap: "scale",
    feDistantLight: "azimuth elevation",
    feDropShadow: "dx dy",
    feOffset: "dx dy",
    fePointLight: "x y z",
    feSpecularLighting: "specularConstant specularExponent surfaceScale",
    feSpotLight:
      "limitingConeAngle pointsAtX pointsAtY pointsAtZ specularExponent x y z",
    feTurbulence: "numOctaves seed"
  })) {
    for (const key of names.split(" ")) {
      run(
        owner(tag) + "." + key,
        create(tag) +
          `const a=e.${key};e.setAttribute('${key}','2');print(a===e.${key},a.baseVal,a.animVal);a.baseVal=3;print(e.getAttribute('${key}'),a.animVal,Reflect.set(a,'animVal',4),a.animVal);`
      );
    }
  }
  for (const [tag, attr] of [
    ["feGaussianBlur", "stdDeviation"],
    ["feDropShadow", "stdDeviation"],
    ["feMorphology", "radius"],
    ["feTurbulence", "baseFrequency"],
    ["feConvolveMatrix", "order"],
    ["feConvolveMatrix", "kernelUnitLength"],
    ["feDiffuseLighting", "kernelUnitLength"],
    ["feSpecularLighting", "kernelUnitLength"]
  ]) {
    for (const axis of ["X", "Y"]) {
      const key = attr + axis;
      run(
        owner(tag) + "." + key,
        create(tag) +
          `const a=e.${key};e.setAttribute('${attr}','2 3');print(a===e.${key},a.baseVal,a.animVal);e.setAttribute('${attr}','4');print(a.baseVal,a.animVal);a.baseVal=5;print(e.getAttribute('${attr}'),a.baseVal,a.animVal);`
      );
    }
  }
  for (const [tag, attr] of [
    ["feColorMatrix", "values"],
    ["feFuncA", "tableValues"],
    ["feConvolveMatrix", "kernelMatrix"]
  ]) {
    run(
      owner(tag) + "." + attr,
      create(tag) +
        `const a=e.${attr};e.setAttribute('${attr}','2,3 4');print(a.baseVal.numberOfItems,a.animVal.getItem(2).value);a.baseVal.getItem(1).value=7;print(e.getAttribute('${attr}'),a.animVal.getItem(1).value);try{a.animVal.clear()}catch(err){print(err instanceof DOMException && err.name==='NoModificationAllowedError')}`
    );
  }
  run(
    "SVGFEConvolveMatrixElement.preserveAlpha",
    create("feConvolveMatrix") +
      `const a=e.preserveAlpha;e.setAttribute('preserveAlpha','true');print(a.baseVal,a.animVal);a.baseVal=false;print(a.animVal,e.getAttribute('preserveAlpha'));`
  );
}

function svgAttributes({ run }: Browser) {
  // Parse the attribute, update it through baseVal, then reject the unknown enum value.
  for (const [tag, owner, key, text, second] of [
    ["feFuncA", "ComponentTransferFunction", "type", "gamma", "2"],
    ["feBlend", "FEBlend", "mode", "overlay", "3"],
    ["feColorMatrix", "FEColorMatrix", "type", "hueRotate", "2"],
    ["feComposite", "FEComposite", "operator", "arithmetic", "4"],
    ["feConvolveMatrix", "FEConvolveMatrix", "edgeMode", "wrap", "1"],
    ["feDisplacementMap", "FEDisplacementMap", "xChannelSelector", "B", "1"],
    ["feDisplacementMap", "FEDisplacementMap", "yChannelSelector", "G", "4"],
    ["feMorphology", "FEMorphology", "operator", "dilate", "1"],
    ["feTurbulence", "FETurbulence", "stitchTiles", "stitch", "2"],
    ["feTurbulence", "FETurbulence", "type", "fractalNoise", "2"],
    ["linearGradient", "Gradient", "spreadMethod", "reflect", "3"],
    ["marker", "Marker", "markerUnits", "userSpaceOnUse", "2"],
    ["text", "TextContent", "lengthAdjust", "spacingAndGlyphs", "1"],
    ["textPath", "TextPath", "method", "stretch", "1"],
    ["textPath", "TextPath", "spacing", "exact", "1"],
    ...[
      ["linearGradient", "Gradient", "gradientUnits"],
      ["mask", "Mask", "maskUnits"],
      ["mask", "Mask", "maskContentUnits"],
      ["pattern", "Pattern", "patternUnits"],
      ["pattern", "Pattern", "patternContentUnits"],
      ["filter", "Filter", "filterUnits"],
      ["filter", "Filter", "primitiveUnits"],
      ["clipPath", "ClipPath", "clipPathUnits"]
    ].map((r) => [...r, "objectBoundingBox", "1"])
  ]) {
    run(
      "SVG" + owner + "Element." + key,
      create(tag) +
        `const a=e.${key};e.setAttribute('${key}','${text}');print(a===e.${key},a.baseVal,a.animVal);a.baseVal=${second};print(e.getAttribute('${key}'),a.animVal);try{a.baseVal=0}catch(err){print(err instanceof TypeError)}print(a.baseVal,e.getAttribute('${key}'));`
    );
  }
  for (const [tag, name] of [
    ["feGaussianBlur", "SVGFEGaussianBlurElement"],
    ["feDropShadow", "SVGFEDropShadowElement"]
  ]) {
    run(
      name + ".setStdDeviation",
      create(tag) +
        `e.setAttribute('stdDeviation','5 6');const x=e.stdDeviationX,y=e.stdDeviationY;print(x.baseVal,y.animVal);e.setStdDeviation(7,8);print(x.baseVal,y.baseVal,x.animVal,y.animVal);e.setAttribute('stdDeviation','9');print(x.baseVal,y.animVal);`
    );
  }
  for (const [tag, name] of [
    ["filter", "SVGFilterElement"],
    ["feOffset", "SVGFilterPrimitiveStandardAttributes"]
  ]) {
    for (const key of ["x", "y", "width", "height"]) {
      run(
        name + "." + key,
        create(tag) +
          `const a=e.${key};e.setAttribute('${key}','25%');print(a.baseVal.valueInSpecifiedUnits,a.animVal.valueAsString);a.baseVal.valueAsString='16px';print(e.getAttribute('${key}'),a.animVal.value);`
      );
    }
  }
  run(
    "SVGFilterPrimitiveStandardAttributes.result",
    create("feOffset") +
      `const a=e.result;e.setAttribute('result','before');print(a.baseVal,a.animVal);a.baseVal='after';print(a.animVal,e.getAttribute('result'));`
  );
}

function svgInterfaces({ run }: Browser) {
  for (const [owner, tag, parent] of [
    ["SVGAnimationElement", "animate", "SVGElement"],
    ["SVGComponentTransferFunctionElement", "feFuncR", "SVGElement"],
    ["SVGElement", "g", "Element"],
    ["SVGGeometryElement", "rect", "SVGGraphicsElement"],
    ["SVGGradientElement", "linearGradient", "SVGElement"],
    ["SVGGraphicsElement", "g", "SVGElement"],
    ["SVGTextContentElement", "text", "SVGGraphicsElement"],
    ["SVGTextPositioningElement", "tspan", "SVGTextContentElement"]
  ]) {
    run(
      owner,
      create(tag) +
        `print(e instanceof ${owner},typeof ${owner});try{new ${owner}()}catch(err){print(err instanceof TypeError)}`
    );
    run(
      owner + ".prototype",
      create(tag) +
        `print(${owner}.prototype.isPrototypeOf(e),Object.getPrototypeOf(${owner}.prototype)===${parent}.prototype,${owner}.prototype.constructor===${owner});`
    );
    const setup =
      create(tag) +
      `const t:${owner}=e;let count=0;const h=(event:Event)=>{if(event.currentTarget===t&&event.target===e)count++};`;
    run(
      owner + ".addEventListener",
      setup +
        `t.addEventListener('sample',h,{once:true});t.dispatchEvent(new Event('sample'));t.dispatchEvent(new Event('sample'));print(count);`
    );
    run(
      owner + ".removeEventListener",
      setup +
        `t.addEventListener('sample',h,true);t.removeEventListener('sample',h,false);t.dispatchEvent(new Event('sample'));print(count);t.removeEventListener('sample',h,true);t.dispatchEvent(new Event('sample'));print(count);`
    );
  }
  run(
    "SVGUnitTypes",
    `print(typeof window.SVGUnitTypes,typeof SVGUnitTypes,SVGUnitTypes.name,window.SVGUnitTypes===SVGUnitTypes);try{new SVGUnitTypes()}catch(err){print(err instanceof TypeError)}`
  );
  run(
    "SVGUnitTypes.prototype",
    `print(Object.getPrototypeOf(SVGUnitTypes.prototype)===Object.prototype,SVGUnitTypes.prototype.constructor===SVGUnitTypes);`
  );
}
