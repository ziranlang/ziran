import fs from "node:fs";
import path from "node:path";
import { createHash } from "node:crypto";
import ts from "typescript";

// Writes inventory.json: every chart of the community package with its properties, and
// those of its axes and series, as its own types declare them.
//   node --experimental-transform-types tests/coverage/x-charts/refresh.ts
const root = path.resolve(import.meta.dirname, "../../..");
const installed = path.join(root, "node_modules/@mui/x-charts");
const { version } = JSON.parse(
  fs.readFileSync(path.join(installed, "package.json"), "utf8")
);
const groups: Record<string, string> = {
  BarChart: "BarChartProps",
  BarSeries: "BarSeries",
  LineChart: "LineChartProps",
  LineSeries: "LineSeries",
  PieChart: "PieChartProps",
  PieSeries: "PieSeries",
  ScatterChart: "ScatterChartProps",
  ScatterSeries: "ScatterSeries",
  RadarChart: "RadarChartProps",
  RadarSeries: "RadarSeries",
  XAxis: "XAxis",
  YAxis: "YAxis",
  ChartsLegend: "ChartsLegendProps",
  ChartsTooltip: "ChartsTooltipProps"
};
const probe = path.join(root, "tests/coverage/x-charts/.types.ts");
const text = `import type { ${Object.values(groups).join(", ")} } from "@mui/x-charts";
${Object.entries(groups)
  .map(([name, type]) => `export type _${name} = ${type};`)
  .join("\n")}`;
const options: ts.CompilerOptions = {
  module: ts.ModuleKind.ESNext,
  moduleResolution: ts.ModuleResolutionKind.Bundler,
  jsx: ts.JsxEmit.ReactJSX,
  skipLibCheck: true,
  strict: true
};
const host = ts.createCompilerHost(options);
const { getSourceFile, fileExists } = host;
host.fileExists = (file) => file === probe || fileExists(file);
host.getSourceFile = (file, ...rest) =>
  file === probe
    ? ts.createSourceFile(file, text, ts.ScriptTarget.ESNext, true)
    : getSourceFile(file, ...rest);
const program = ts.createProgram([probe], options, host);
const checker = program.getTypeChecker();
const url = `https://cdn.jsdelivr.net/npm/@mui/x-charts@${version}/index.mjs`;
const features: { id: string; name: string; url: string; category: string }[] = [];
for (const node of program.getSourceFile(probe)!.statements) {
  if (!ts.isTypeAliasDeclaration(node)) {
    continue;
  }
  const group = node.name.text.slice(1);
  const type = checker.getTypeAtLocation(node);
  const names = new Set<string>();
  // An axis is a union of its scales; each has properties of its own.
  for (const part of type.isUnion() ? type.types : [type]) {
    for (const property of checker.getPropertiesOfType(part)) {
      const files = property.declarations?.map((d) => d.getSourceFile().fileName) ?? [];
      // The attributes of every SVG element are React's, not the package's.
      if (files.some((file) => file.includes("/@mui/x-"))) {
        names.add(property.name);
      }
    }
  }
  if (!names.size) {
    throw Error(`No properties in ${group}`);
  }
  features.push({ id: group, name: group, url, category: group });
  for (const name of [...names].sort()) {
    const id = `${group}.${name}`;
    features.push({ id, name: id, url, category: group });
  }
}
const source = fs.readFileSync(path.join(installed, "index.mjs"));
const inventory = {
  $schema: "../inventory.schema.json",
  suite: "x-charts",
  sources: [
    {
      name: "@mui/x-charts index.mjs",
      version,
      url,
      sha256: createHash("sha256").update(source).digest("hex"),
      license: "MIT"
    }
  ],
  features,
  excluded: []
};
fs.writeFileSync(
  path.join(import.meta.dirname, "inventory.json"),
  JSON.stringify(inventory, null, 2) + "\n"
);
console.log(`@mui/x-charts ${version}: ${features.length} inventory entries`);
