import type { Case } from "./cases.ts";
export const imageParams: Case[] = [];
const pkg = "javax.imageio.",
  read = pkg + "ImageReadParam",
  write = pkg + "ImageWriteParam",
  jpeg = pkg + "plugins.jpeg.JPEGImageWriteParam",
  bmp = pkg + "plugins.bmp.BMPImageWriteParam",
  image = pkg + "IIOImage",
  base = pkg + "IIOParam";
const img = "var im=new java.awt.image.BufferedImage(6,8,1);";
function group(owner: string, init: string, rows: string[][]) {
  for (const [sig, expression, op = ""] of rows) {
    const api = owner + "." + sig;
    imageParams.push({
      id: "image-params-" + api,
      api,
      batch: true,
      section: "",
      setup: init + op,
      expression
    });
  }
}
const sub = "a.setSourceSubsampling(3,4,1,2);",
  region = "var r=new java.awt.Rectangle(2,3,7,8);a.setSourceRegion(r);r.width=5;",
  offset = "var p=new java.awt.Point(3,-7);a.setDestinationOffset(p);p.x=9;";
group(base, `${base} a=new ${read}();`, [
  ["getSourceRegion()", "a.getSourceRegion().width", region],
  [
    "setSourceRegion(java.awt.Rectangle)",
    "a.getSourceRegion().x",
    region + "a.getSourceRegion().x=42;"
  ],
  [
    "getSourceBands()",
    "a.getSourceBands()[1]",
    "a.setSourceBands(new int[]{3,1});a.getSourceBands()[1]=4;"
  ],
  [
    "setSourceBands(int[])",
    "a.getSourceBands()[0]",
    "int[] b={5,3};a.setSourceBands(b);b[0]=1;"
  ],
  ["getDestinationOffset()", "a.getDestinationOffset().x", offset],
  ["setDestinationOffset(java.awt.Point)", "a.getDestinationOffset().y", offset],
  [
    "setSourceSubsampling(int,int,int,int)",
    "a.getSourceXSubsampling()+a.getSubsamplingYOffset()",
    sub
  ],
  ...[
    "SourceXSubsampling",
    "SourceYSubsampling",
    "SubsamplingXOffset",
    "SubsamplingYOffset"
  ].map((k) => ["get" + k + "()", "a.get" + k + "()", sub]),
  ["hasController()", "a.hasController()"],
  ["getController()", "a.getController()==null"],
  ["getDefaultController()", "a.getDefaultController()==null"],
  [
    "setController(javax.imageio.IIOParamController)",
    "a.hasController()",
    "a.setController(null);"
  ],
  ["getDestinationType()", "a.getDestinationType()==null"],
  [
    "setDestinationType(javax.imageio.ImageTypeSpecifier)",
    "a.getDestinationType()==null",
    "a.setDestinationType(null);"
  ]
]);
const pass = "a.setSourceProgressivePasses(4,7);";
group(read, `var a=new ${read}();`, [
  ["ImageReadParam()", "a.getSourceMaxProgressivePass()"],
  ["canSetSourceRenderSize()", "a.canSetSourceRenderSize()"],
  ["getSourceRenderSize()", "a.getSourceRenderSize()==null"],
  ["setSourceProgressivePasses(int,int)", "a.getSourceMaxProgressivePass()", pass],
  ...["MaxProgressivePass", "MinProgressivePass", "NumProgressivePasses"].map((k) => [
    "getSource" + k + "()",
    "a.getSource" + k + "()",
    pass
  ]),
  [
    "getDestinationBands()",
    "a.getDestinationBands()[0]",
    "a.setDestinationBands(new int[]{4,1});a.getDestinationBands()[0]=0;"
  ],
  [
    "setDestinationBands(int[])",
    "a.getDestinationBands()[1]",
    "int[] b={1,3};a.setDestinationBands(b);b[1]=0;"
  ],
  ["getDestination()", "a.getDestination().getWidth()", img + "a.setDestination(im);"],
  [
    "setDestination(java.awt.image.BufferedImage)",
    "a.getDestination()==im",
    img + "a.setDestination(im);"
  ],
  [
    "setDestinationType(javax.imageio.ImageTypeSpecifier)",
    "a.getDestination()==null",
    img + "a.setDestination(im);a.setDestinationType(null);"
  ]
]);
group(write, `var a=new ${write}(java.util.Locale.ENGLISH);`, [
  ["ImageWriteParam(java.util.Locale)", "a.getLocale().getLanguage()"],
  ["getLocale()", "a.getLocale().getLanguage()"],
  ...[
    "canWriteTiles",
    "canOffsetTiles",
    "canWriteProgressive",
    "canWriteCompressed"
  ].map((k) => [k + "()", "a." + k + "()"])
]);
const comp = "a.setCompressionMode(2);",
  btype = comp + 'a.setCompressionType("BI_RGB");';
group(write, `${write} a=new ${bmp}();`, [
  [
    "getCompressionTypes()",
    "java.util.Arrays.toString(types)",
    "String[] types=a.getCompressionTypes();"
  ],
  ["getCompressionMode()", "a.getCompressionMode()"],
  ["setCompressionMode(int)", "a.getCompressionMode()", comp],
  ["getCompressionType()", "a.getCompressionType()", btype],
  [
    "setCompressionType(java.lang.String)",
    "a.getCompressionType()",
    comp + 'a.setCompressionType("BI_RLE8");'
  ],
  ["getLocalizedCompressionTypeName()", "a.getLocalizedCompressionTypeName()", btype],
  ["getBitRate(float)", "(int)a.getBitRate(0.5f)", btype],
  ["getCompressionQuality()", "(int)(100*a.getCompressionQuality())", btype],
  [
    "setCompressionQuality(float)",
    "(int)(100*a.getCompressionQuality())",
    btype + "a.setCompressionQuality(0.25f);"
  ],
  ["isCompressionLossless()", "a.isCompressionLossless()", btype],
  ["getCompressionQualityValues()", "a.getCompressionQualityValues()==null", btype],
  [
    "getCompressionQualityDescriptions()",
    "a.getCompressionQualityDescriptions()==null",
    btype
  ],
  [
    "unsetCompression()",
    "a.getCompressionType()==null",
    btype + "a.unsetCompression();"
  ]
]);
group(write, `${write} a=new ${jpeg}(null);`, [
  ["getProgressiveMode()", "a.getProgressiveMode()"],
  ["setProgressiveMode(int)", "a.getProgressiveMode()", "a.setProgressiveMode(1);"]
]);
group(bmp, `var a=new ${bmp}();`, [
  ["BMPImageWriteParam()", "a.canWriteCompressed()"],
  ["isTopDown()", "a.isTopDown()"],
  ["setTopDown(boolean)", "a.isTopDown()", "a.setTopDown(true);"]
]);
group(bmp, `var a=new ${bmp}(java.util.Locale.ENGLISH);`, [
  ["BMPImageWriteParam(java.util.Locale)", "a.getLocale().getLanguage()"]
]);
group(jpeg, `var a=new ${jpeg}(null);` + comp, [
  ["JPEGImageWriteParam(java.util.Locale)", "a.getCompressionType()"],
  ["getOptimizeHuffmanTables()", "a.getOptimizeHuffmanTables()"],
  [
    "setOptimizeHuffmanTables(boolean)",
    "a.getOptimizeHuffmanTables()",
    "a.setOptimizeHuffmanTables(true);"
  ],
  ["isCompressionLossless()", "a.isCompressionLossless()"],
  [
    "getCompressionQualityDescriptions()",
    "java.util.Arrays.toString(descriptions)",
    "String[] descriptions=a.getCompressionQualityDescriptions();"
  ],
  ["getCompressionQualityValues()", "(int)(100*a.getCompressionQualityValues()[2])"],
  [
    "unsetCompression()",
    "(int)(100*a.getCompressionQuality())",
    "a.setCompressionQuality(0.25f);a.unsetCompression();"
  ]
]);
const frame = img + `var a=new ${image}(im,null,null);`,
  raster = img + `var a=new ${image}(im.getRaster(),null,null);`;
group(image, frame, [
  [
    "IIOImage(java.awt.image.RenderedImage,java.util.List,javax.imageio.metadata.IIOMetadata)",
    "a.hasRaster()"
  ],
  ["getRenderedImage()", "a.getRenderedImage()==im"],
  ["getMetadata()", "a.getMetadata()==null"],
  [
    "setMetadata(javax.imageio.metadata.IIOMetadata)",
    "a.getMetadata()==null",
    "a.setMetadata(null);"
  ],
  [
    "setRaster(java.awt.image.Raster)",
    "a.hasRaster()&&a.getRenderedImage()==null",
    "a.setRaster(im.getRaster());"
  ],
  ["getNumThumbnails()", "a.getNumThumbnails()"],
  ["getThumbnails()", "a.getThumbnails()==null"],
  [
    "setThumbnails(java.util.List)",
    "a.getNumThumbnails()",
    "a.setThumbnails(java.util.List.of(im));"
  ],
  [
    "getThumbnail(int)",
    "a.getThumbnail(0).getWidth()",
    "a.setThumbnails(java.util.List.of(im));"
  ]
]);
group(image, raster, [
  [
    "IIOImage(java.awt.image.Raster,java.util.List,javax.imageio.metadata.IIOMetadata)",
    "a.getRenderedImage()==null"
  ],
  ["hasRaster()", "a.hasRaster()"],
  ["getRaster()", "a.getRaster().getHeight()"],
  [
    "setRenderedImage(java.awt.image.RenderedImage)",
    "a.getRaster()==null",
    "a.setRenderedImage(im);"
  ]
]);
const jp = pkg + "plugins.jpeg.",
  qt = jp + "JPEGQTable",
  ht = jp + "JPEGHuffmanTable",
  jr = jp + "JPEGImageReadParam";
const quant = `int[] data=new int[64];data[3]=140;var q=new ${qt}(data);data[3]=0;`,
  huff = `var h=new ${ht}(new short[]{1,1},new short[]{5,6});`;
group(qt, quant, [
  ["JPEGQTable(int[])", "q.getTable()[3]"],
  ["getTable()", "q.getTable()[3]", "q.getTable()[3]=1;"],
  ["getScaledInstance(float,boolean)", "q.getScaledInstance(2.0f,true).getTable()[3]"]
]);
group(ht, huff, [
  ["JPEGHuffmanTable(short[],short[])", "h.getValues()[0]"],
  ["getLengths()", "h.getLengths()[1]", "h.getLengths()[1]=0;"],
  ["getValues()", "h.getValues()[1]", "h.getValues()[1]=2;"]
]);
group(jr, `var a=new ${jr}();`, [["JPEGImageReadParam()", "a.areTablesSet()"]]);
for (const [owner, method, locale] of [
  [jr, "Decode", ""],
  [jpeg, "Encode", "null"]
]) {
  const init =
    quant +
    huff +
    `var a=new ${owner}(${locale});${qt}[] qs={q};${ht}[] hs={h};a.set${method}Tables(qs,hs,hs);`;
  group(owner, init, [
    ["areTablesSet()", "a.areTablesSet()"],
    ["getQTables()", "a.getQTables()[0].getTable()[3]"],
    ["getACHuffmanTables()", "a.getACHuffmanTables()[0].getValues()[0]"],
    ["getDCHuffmanTables()", "a.getDCHuffmanTables()[0].getValues()[1]"],
    [`set${method}Tables(${qt}[],${ht}[],${ht}[])`, "a.getQTables().length"],
    [`unset${method}Tables()`, "a.areTablesSet()", `a.unset${method}Tables();`]
  ]);
}
