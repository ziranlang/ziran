import type { Probe } from "../components/run.ts";

// Everything a chart draws, in order, with its place, size and color. Both sides run
// this in their page, so it can use nothing from here.
const drawing: Probe["read"] = (node) => {
  const svg = node.querySelector(".MuiChartsSvgLayer-root");
  const round = (value: string | number | null) =>
    Math.round(Number(value ?? 0) * 100) / 100 + 0;
  const style = (globalThis as any).ziranStyle ?? getComputedStyle;
  // The commands of a path with their numbers, quantized to a twentieth of a
  // pixel, so that a curve of the original and ours compares by its geometry
  // while a last digit of arithmetic stays forgiven.
  const shape = (d: string) =>
    (d.match(/[a-zA-Z]+|-?\d*\.?\d+(?:e[-+]?\d+)?/gi) ?? [])
      .map((part) =>
        /^[a-zA-Z]/.test(part) ? part : Math.round(Number(part) * 20) / 20 + 0
      )
      .join(" ");
  const lines: string[] = [];
  const visit = (parent: Element, x: number, y: number) => {
    for (const child of parent.children) {
      const get = (name: string) => child.getAttribute(name);
      const kind = /Mui\w+-(\w+)/.exec(
        (get("class") ?? "").replace(/MuiCharts-\w+/g, "")
      )?.[1];
      const across = (name: string) => round(x + Number(get(name) ?? 0));
      const down = (name: string) => round(y + Number(get(name) ?? 0));
      if (child.localName === "g") {
        const [, dx = 0, dy = 0] =
          /^translate\(([^,]+),([^)]+)\)$/.exec(get("transform") ?? "") ?? [];
        visit(child, x + Number(dx), y + Number(dy));
      } else if (child.localName === "line") {
        lines.push(
          `${kind} ${across("x1")},${down("y1")} to ${across("x2")},${down("y2")}`
        );
      } else if (child.localName === "rect") {
        lines.push(
          `${kind} ${across("x")},${down("y")} ${round(get("width"))}x${round(get("height"))} ${get("fill")}`
        );
      } else if (child.localName === "path") {
        lines.push(
          [
            kind,
            shape(get("d") ?? ""),
            get("fill") ?? "-",
            get("stroke") ?? "-",
            get("stroke-width") ?? "-",
            get("filter") ?? "-",
            ...[...child.attributes]
              .filter((own) => own.name === "transform")
              .map((own) => own.value)
          ].join(" ")
        );
      } else if (child.localName === "circle") {
        const fifth = (value: number) => Math.round(value * 20) / 20 + 0;
        lines.push(
          [
            kind,
            `${fifth(Number(get("cx") ?? 0) + x)},${fifth(Number(get("cy") ?? 0) + y)}`,
            fifth(Number(get("r") ?? 0)),
            get("fill"),
            get("stroke"),
            ...[...child.attributes]
              .filter((own) => own.name === "transform")
              .map((own) => own.value)
          ].join(" ")
        );
      } else if (child.localName === "text") {
        const turn = /rotate\(([^,]+)/.exec(get("transform") ?? "")?.[1];
        const css = style(child);
        lines.push(
          [
            JSON.stringify(child.textContent),
            across("x") + "," + down("y"),
            get("text-anchor") ?? css.textAnchor,
            get("dominant-baseline") ?? css.dominantBaseline,
            css.fontSize,
            ...(turn ? [turn + " degrees"] : [])
          ].join(" ")
        );
      }
    }
  };
  if (svg) {
    visit(svg, 0, 0);
  }
  return `${svg?.getAttribute("viewBox")}\n${lines.join("\n")}`;
};

// MUI clips rectangles with stack and plot paths. Ziran cuts the outline
// directly. Compare the visible spans at the same pixel centers in both SVGs.
const visibleBars: Probe["read"] = (node) => {
  const context = node.ownerDocument.createElement("canvas").getContext("2d")!;
  const shape = (element: Element) => {
    if (element.localName === "path") {
      return new Path2D(element.getAttribute("d")!);
    }
    if (element.localName !== "rect") {
      throw new Error("Unexpected bar shape");
    }
    const path = new Path2D();
    const get = (name: string) => Number(element.getAttribute(name));
    path.rect(get("x"), get("y"), get("width"), get("height"));
    return path;
  };
  const clips = [...node.querySelectorAll("clipPath")];
  const bars = [...node.querySelectorAll(".MuiBarChart-element")];
  let visible = false;
  const result = bars.map((bar) => {
    const paths = [shape(bar)];
    for (let el: Element | null = bar; el && el !== node; el = el.parentElement) {
      const clip = el.getAttribute("clip-path");
      if (!clip) {
        continue;
      }
      const mask = clips.find((c) => clip === `url(#${c.id})`);
      if (!mask || mask.children.length !== 1) {
        throw new Error(`Unknown clip ${clip}`);
      }
      paths.push(shape(mask.children[0]));
    }
    const rows = [];
    for (let y = 2.5; y < 300; y += 5) {
      let start = -1,
        end = -1;
      for (let x = 2.5; x < 500; x += 5) {
        if (paths.every((path) => context.isPointInPath(path, x, y))) {
          if (start < 0) {
            start = x;
          }
          end = x;
          visible = true;
        }
      }
      if (start >= 0) {
        rows.push(`${y}=${start}-${end}`);
      }
    }
    return `${bar.getAttribute("fill")} ${rows.join(" ")}`;
  });
  if (!visible) {
    throw new Error("No visible bars");
  }
  return result.join("\n");
};

const legend: Probe["read"] = (node) =>
  [...node.querySelectorAll("li")]
    .map((item) => {
      const mark = item.querySelector("rect");
      return [
        item.getAttribute("data-series"),
        item.textContent,
        mark?.getAttribute("fill"),
        item.className
      ].join(" ");
    })
    .join("\n") || "no legend";

const size = "width={500} height={300} skipAnimation";

function bars(feature: string, id: string, props: string, extra: Partial<Probe> = {}) {
  return {
    id: `x-charts-${id}`,
    feature,
    materialImports: ["BarChart"],
    source: `function App() { return <div id="probe"><BarChart ${/width=|height=/.test(props) ? "skipAnimation" : size} ${props} /></div>; }`,
    read: drawing,
    expected: [],
    ...extra
  };
}

function scatters(
  feature: string,
  id: string,
  props: string,
  extra: Partial<Probe> = {}
) {
  return {
    id: `x-charts-${id}`,
    feature,
    materialImports: ["ScatterChart"],
    source: `function App() { return <div id="probe"><ScatterChart ${/width=|height=/.test(props) ? "skipAnimation" : size} ${props} /></div>; }`,
    read: drawing,
    expected: [],
    ...extra
  };
}

function pies(feature: string, id: string, props: string, extra: Partial<Probe> = {}) {
  return {
    id: `x-charts-${id}`,
    feature,
    materialImports: ["PieChart"],
    source: `function App() { return <div id="probe"><PieChart ${/width=|height=/.test(props) ? "skipAnimation" : size} ${props} /></div>; }`,
    read: drawing,
    expected: [],
    ...extra
  };
}

function radars(
  feature: string,
  id: string,
  props: string,
  extra: Partial<Probe> = {}
) {
  return {
    id: `x-charts-${id}`,
    feature,
    materialImports: ["RadarChart"],
    source: `function App() { return <div id="probe"><RadarChart ${/width=|height=/.test(props) ? "skipAnimation" : size} ${props} /></div>; }`,
    read: drawing,
    expected: [],
    ...extra
  };
}

function lines(feature: string, id: string, props: string, extra: Partial<Probe> = {}) {
  return {
    id: `x-charts-${id}`,
    feature,
    materialImports: ["LineChart"],
    source: `function App() { return <div id="probe"><LineChart ${/width=|height=/.test(props) ? "skipAnimation" : size} ${props} /></div>; }`,
    read: drawing,
    expected: [],
    ...extra
  };
}

const names = `xAxis={[{ data: ["One", "Two", "Three"] }]}`;
const one = `series={[{ data: [4, 3, 5] }]}`;
const two = `series={[{ data: [4, 3, 5] }, { data: [1, -6, 3] }]}`;
const axis = (settings: string, data = `["One", "Two", "Three"]`) =>
  `${two} xAxis={[{ data: ${data}, ${settings} }]}`;
const values = (settings: string, series = two) =>
  `${series} ${names} yAxis={[{ ${settings} }]}`;
const stack = (settings: string, more = "") =>
  `series={[{ data: [4, 3, 5], stack: "a", ${settings} }, { data: [1, -6, 3], stack: "a" }, { data: [2, 2, null], stack: "a" } ${more}]} ${names}`;
const lineNames = `xAxis={[{ data: ["One", "Two", "Three"], scaleType: "point" }]}`;
const lineValues = (settings: string) =>
  `series={[{ data: [4, 3, 5] }, { data: [1, 6, 3] }]} ${lineNames} yAxis={[{ ${settings} }]}`;
const lineStack = (area = "", more = "") =>
  `series={[{ data: [4, 3, 5], stack: "a"${area}${more} }, { data: [1, 6, 3], stack: "a"${area} }, { data: [2, 2, null], stack: "a"${area} }]} ${lineNames}`;

const legendMarks: Probe["read"] = (node) =>
  [...node.querySelectorAll("li svg")]
    .map((svg) =>
      [
        svg.getAttribute("viewBox"),
        ...[...svg.children].map((shape) =>
          [
            shape.localName,
            ...[
              "width",
              "height",
              "r",
              "cx",
              "cy",
              "fill",
              "d",
              "stroke",
              "stroke-width"
            ].map((name) => shape.getAttribute(name))
          ].join(" ")
        )
      ].join(" ")
    )
    .join("\n");

const chartProbes = [
  ["Line", lines, one],
  ["Scatter", scatters, `series={[{ data: [{x:1,y:2},{x:3,y:4}] }]}`],
  ["Pie", pies, `series={[{ data: [{value:2},{value:3}] }]}`],
  ["Radar", radars, `radar={{ metrics: ["A","B","C"] }} ${one}`]
] as const;

const allCharts = [...chartProbes, ["Bar", bars, one]] as const;

// Generated chart prefixes differ between renderers. Resolve each actual
// paint reference against this SVG before comparing the axis and all stops.
const gradients: Probe["read"] = (node) => {
  const defs = [...node.querySelectorAll("linearGradient")];
  const name = (id: string) => id.slice(id.indexOf("-gradient-"));
  const attrs = (el: Element, keys: string[]) =>
    keys
      .map((key) => {
        const value = el.getAttribute(key) ?? "";
        if (key === "id") {
          return name(value);
        }
        if (!value.startsWith("url(#")) {
          return value;
        }
        const id = value.slice(5, -1);
        if (!defs.some((d) => d.getAttribute("id") === id)) {
          throw Error("Unresolved gradient " + id);
        }
        return name(id);
      })
      .join(" ");
  const shapes = [
    ...node.querySelectorAll(
      ".MuiLineChart-line, .MuiLineChart-area, .MuiLineChart-mark, .MuiScatterChart-marker, .MuiBarChart-element"
    )
  ];
  return [
    ...shapes.map((el) => attrs(el, ["stroke", "fill", "filter", "r"])),
    ...defs.map((el) =>
      [
        attrs(el, ["id", "gradientUnits", "x1", "x2", "y1", "y2"]),
        ...[...el.querySelectorAll("stop")].map(
          (stop) =>
            `${Math.round(Number(stop.getAttribute("offset")) * 1e6)} ${attrs(stop, ["stop-color", "stop-opacity"])}`
        )
      ].join("|")
    )
  ].join("\n");
};

const legendOptions: Probe["read"] = (node) => {
  const list = node.querySelector("ul")!;
  const classes = (element: Element) =>
    [...element.classList]
      .filter((c) => c.startsWith("custom-") || c.startsWith("MuiChartsLegend-"))
      .sort()
      .join(" ");
  return [
    classes(list),
    ((globalThis as any).ziranStyle ?? getComputedStyle)(list).flexDirection,
    list.getAttribute("tabindex"),
    ...[...list.querySelectorAll("li")].map((item) =>
      [
        item.getAttribute("data-series"),
        item.getAttribute("data-index"),
        item.textContent,
        ...[
          item,
          item.firstElementChild!,
          item.firstElementChild!.children[0],
          item.firstElementChild!.children[1]
        ].map(classes)
      ].join("/")
    )
  ].join("\n");
};
const labelled = `series={[{id:"north",label:"North",data:[2,4,3]},{id:"south",label:"South",data:[6,3,1]}]}`;
const slices = `series={[{id:"sales",data:[{value:1},{label:"West",value:2,color:"#884422"},{label:"East",value:3,color:"#228844"}]}]}`;

const slotOrder: Probe["read"] = (node) =>
  [...node.querySelectorAll(".slot-tools,.slot-key,ul,.MuiChartsSvgLayer-root")]
    .map((element) =>
      element.matches(".MuiChartsSvgLayer-root")
        ? "plot"
        : element.localName + ":" + element.textContent
    )
    .join("/");
const customSlots = `slots={{toolbar: (props)=><div className="slot-tools">{props.title}</div>,legend: (props)=><span className="slot-key">{props.direction+"/"+props.classes?.root+"/"+props.className}</span>}} slotProps={{toolbar:{title:"Export"},legend:{className:"key"}}}`;

// Fixed plot coordinates keep the pointer independent of the two renderers' DOM.
function pointClick(
  chart: string,
  props: string,
  points: [number, number][],
  expected: string[],
  id = chart,
  pathCallback?: "onLineClick" | "onAreaClick"
): Probe {
  const pie = chart === "PieChart";
  const callback =
    pathCallback ?? (pie || chart === "ScatterChart" ? "onItemClick" : "onMarkClick");
  const detail = pie
    ? `+":"+slice.id+":"+slice.dataIndex+":"+slice.value+":"+slice.formattedValue+":"+slice.color`
    : "";
  return {
    id: `x-charts-point-click-${id}`,
    feature: `${chart}.${callback}`,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [message,setMessage]=useState("ready");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props} ${callback}={(event,item${pie ? ",slice" : ""})=>setMessage(item.type+":"+item.seriesId+":"+item.dataIndex${detail})}/><span id="message">{message}</span></div>;}`,
    steps: points.map((at) => ({ at })),
    read: (node) => node.querySelector("#message")!.textContent!,
    expected: ["ready", ...expected]
  };
}

// Compare the actual axis subtree, keeping user classes and slot output while
// ignoring generated Emotion class names. Transforms are local SVG coordinates.
const axisParts: Probe["read"] = (node) => {
  const axes = [...node.querySelectorAll(".MuiChartsAxis-root")];
  if (!axes.length) {
    throw new Error("No rendered axes");
  }
  return axes
    .map((axis) =>
      [axis, ...axis.querySelectorAll("*")]
        .filter((el) => el.localName !== "tspan")
        .map((el) => {
          const classes = (el.getAttribute("class") ?? "")
            .split(/\s+/)
            .filter((c) => c.startsWith("test-") || c.startsWith("MuiChartsAxis-"))
            .sort();
          const attrs = [
            "data-axis-id",
            "transform",
            "data-part",
            "x1",
            "y1",
            "x2",
            "y2",
            "x",
            "y",
            "cx",
            "cy",
            "r"
          ]
            .map((key) => {
              const value = el.getAttribute(key);
              if (!value || value === "0") {
                return "";
              }
              return (
                key +
                "=" +
                value.replace(/-?\d+(?:\.\d+)?/g, (n) =>
                  String(Math.round(Number(n) * 100) / 100)
                )
              );
            })
            .filter(Boolean);
          return [
            el.localName,
            ...classes,
            ...attrs,
            el.localName === "text" ? el.textContent : ""
          ].join(" ");
        })
        .join("\n")
    )
    .join("\n");
};

function axisPart(
  direction: "X" | "Y",
  property: string,
  id: string,
  attributes: string,
  config = ""
): Probe {
  const axis = `Charts${direction}Axis`;
  const x = direction === "X";
  const settings = x
    ? `xAxis={[{id:"categories",scaleType:"point",data:[0,1,2],label:"Year",${config}}]}`
    : `yAxis={[{id:"amount",min:0,max:6,tickInterval:[0,3,6],label:"Sales",${config}}]}`;
  return {
    id: `x-charts-axis-part-${direction}-${id}`,
    feature: `${direction}Axis.${property}`,
    materialImports: ["ChartsContainer", axis, "LinePlot"],
    source: `function App() { return <div id="probe"><ChartsContainer ${size} series={[{type:"line",data:[1,5,2]}]} ${settings}><LinePlot/><${axis} ${attributes}/></ChartsContainer></div>; }`,
    read: axisParts,
    expected: []
  };
}

// Read the rendered SVG attributes directly, including the different paint
// rules for areas, marks and labels. The SVG default for opacity is one.
const emphasis: Probe["read"] = (node) => {
  const marks = node.querySelectorAll(
    ".MuiBarChart-element,.MuiBarChart-label,.MuiLineChart-line,.MuiLineChart-area,.MuiLineChart-mark,.MuiScatterChart-marker,.MuiRadarChart-seriesArea,.MuiRadarChart-seriesMark,.MuiPieChart-arc,.MuiPieChart-arcLabel"
  );
  if (!marks.length) {
    throw new Error("No chart elements");
  }
  return [...marks]
    .map((mark) => {
      const attr = (name: string) => mark.getAttribute(name);
      const opacity = Number(attr("opacity") ?? 1);
      return [
        mark.localName,
        attr("data-highlighted"),
        attr("data-faded"),
        attr("filter") ?? "none",
        attr("r"),
        opacity * Number(attr("fill-opacity") ?? 1),
        opacity * Number(attr("stroke-opacity") ?? 1),
        attr("stroke-width")
      ].join("/");
    })
    .join("\n");
};

function emphasisCases() {
  return allCharts.flatMap(([name, make]) => {
    const data =
      name === "Scatter"
        ? "[{x:1,y:2},{x:2,y:5},{x:3,y:4}]"
        : name === "Pie"
          ? "[{value:2},{value:5},{value:4}]"
          : "[2,5,4]";
    const extra = name === "Radar" ? 'radar={{metrics:["A","B","C"],max:6}}' : "";
    const options =
      name === "Bar"
        ? 'barLabel:"value",'
        : name === "Line"
          ? "area:true,showMark:true,"
          : name === "Radar"
            ? "fillArea:true,"
            : name === "Pie"
              ? 'arcLabel:"value",outerRadius:65,'
              : "";
    const series = (scope: string) =>
      `series={[{id:"a",data:${data},${options}${scope}},{id:"b",data:${data},${options}}]}`;
    return [
      make(
        `${name}Chart.highlightedItem`,
        `emphasis-${name}-selected`,
        `${extra} highlightedItem={{seriesId:"a",dataIndex:1}} ${series('highlightScope:{highlight:"series",fade:"global"}')}`,
        { read: emphasis }
      ),
      make(
        `${name}Series.highlightScope`,
        `emphasis-${name}-scope`,
        `${extra} highlightedItem={{type:"${name.toLowerCase()}",seriesId:"a",dataIndex:1}} ${series('highlightScope:{highlight:"item",fade:"series"}')}`,
        { read: emphasis }
      ),
      make(
        `${name}Chart.highlightedItem`,
        `emphasis-${name}-inactive`,
        `${extra} highlightedItem={{seriesId:"b",dataIndex:0}} ${series('highlightScope:{highlight:"series",fade:"global"}')}`,
        { read: emphasis }
      )
    ];
  });
}

const orderedPie = `id:"p",innerRadius:24,outerRadius:90,data:[{id:"a",value:3,color:"red"},{id:"b",value:1,color:"blue"},{id:"c",value:3,color:"green"},{id:"d",value:2,color:"orange"}]`;
const pieVisibility: Probe["read"] = (node) =>
  [...node.querySelectorAll(".MuiPieChart-arcLabel")]
    .map((el) =>
      [
        el.textContent,
        Number(el.getAttribute("opacity") ?? 1) *
          Number(el.getAttribute("fill-opacity") ?? 1)
      ].join("/")
    )
    .join(" ");

const scatterSet = `series={[{id:"a",label:"First",data:[{x:1,y:2},{x:4,y:6},{x:6,y:4}]},{id:"b",label:"Second",data:[{x:40,y:70},{x:80,y:90}]}]}`;
const radarSet = `radar={{metrics:["A","B","C"]}} series={[{id:"a",label:"First",data:[3,5,2]},{id:"b",label:"Second",data:[9,8,7],fillArea:true}]}`;
const pieSet = `series={[{id:"p",data:[{label:"First",value:2},{label:"Second",value:5}]}]}`;
const visibilityRead: Probe["read"] = (node) =>
  [
    node.querySelector("#log")!.textContent,
    ...[...node.querySelectorAll("li button")].map(
      (el) => el.textContent + "/" + el.classList.contains("MuiChartsLegend-hidden")
    ),
    node.querySelectorAll(".MuiScatterChart-marker,.MuiRadarChart-seriesMark").length,
    ...[...node.querySelectorAll(".MuiPieChart-arc")].map((el) => el.getAttribute("d"))
  ].join("|");

function visibilityClick(
  chart: string,
  props: string,
  feature: string,
  controlled: boolean
): Probe {
  return {
    id: `x-charts-visibility-toggle-${chart}-${controlled}-${feature.split(".").pop()}`,
    feature,
    materialImports: [chart],
    imports: ["useState"],
    source: `function App(){const [log,setLog]=useState("ready");const [hidden,setHidden]=useState<any[]>([]);return <div id="probe"><span id="log">{log}</span><${chart} ${size} ${props} ${controlled ? "hiddenItems={hidden}" : ""} slotProps={{legend:{toggleVisibilityOnClick:true}}} onHiddenItemsChange={items=>{setLog(items.map(item=>item.type+":"+item.seriesId+":"+item.dataIndex).join(","));${controlled ? "setHidden(items);" : ""}}}/></div>;}`,
    steps: [
      "#probe li:last-child button",
      "#probe li:first-child button",
      "#probe li:last-child button",
      "#probe li:first-child button"
    ],
    read: visibilityRead,
    expected: []
  };
}

// MUI keeps collapsed bars and transparent paths in the SVG during a toggle.
// Read both layout and effective paint alpha at every step, including restore.
const stackVisibility: Probe["read"] = (node) => {
  const output = [
    node.querySelector("#log")!.textContent,
    ...[...node.querySelectorAll("li button")].map(
      (el) => el.textContent + "/" + el.classList.contains("MuiChartsLegend-hidden")
    )
  ];
  for (const el of node.querySelectorAll(
    ".MuiBarChart-element,.MuiBarChart-label,.MuiLineChart-line,.MuiLineChart-mark,.MuiLineChart-area"
  )) {
    const attr = (key: string) => el.getAttribute(key);
    const paint = el.classList.contains("MuiLineChart-line")
      ? "stroke-opacity"
      : "fill-opacity";
    output.push(
      [
        el.localName,
        el.textContent,
        Number(attr("opacity") ?? 1) * Number(attr(paint) ?? 1),
        ...["x", "y", "width", "height", "cx", "cy"].map((key) =>
          Math.round(Number(attr(key)) * 100)
        ),
        attr("d"),
        attr("transform")
      ].join("/")
    );
  }
  return output.join("\n");
};

function stackVisibilityCases() {
  return (
    [
      ["Bar", bars],
      ["Line", lines]
    ] as const
  ).flatMap(([name, make]) => {
    const line = name === "Line";
    const data = (stacked: boolean, extra = "") => {
      const options =
        (stacked ? 'stack:"s",' : "") +
        (line ? 'showMark:true,curve:"linear",shape:"circle",' : 'barLabel:"value",');
      return `${line ? lineNames : names} series={[{id:"a",label:"First",${options}data:[2,4,3],${extra}},{id:"b",label:"Second",${options}data:[8,2,6]}]}`;
    };
    const hide = 'hiddenItems={[{seriesId:"a"}]}';
    return [
      make(
        `${name}Chart.hiddenItems`,
        `stack-visibility-${name}-all-domain`,
        `${data(true)} ${hide}`
      ),
      make(
        `${name}Chart.hiddenItems`,
        `stack-visibility-${name}-visible-domain`,
        `${data(true)} ${hide} yAxis={[{domainSeries:"visible"}]}`
      ),
      make(
        `${name}Chart.initialHiddenItems`,
        `stack-visibility-${name}-initial`,
        `${data(false)} initialHiddenItems={[{type:"${name.toLowerCase()}",seriesId:"b"}]}`
      ),
      make(
        `${name}Series`,
        `stack-visibility-${name}-expand`,
        `${data(true, 'stackOffset:"expand"')} ${hide}`
      ),
      ...[false, true].map((controlled) => ({
        ...visibilityClick(
          `${name}Chart`,
          data(true),
          `${name}Chart.onHiddenItemsChange`,
          controlled
        ),
        id: `x-charts-stack-visibility-${name}-toggle-${controlled}`,
        read: stackVisibility
      }))
    ];
  });
}

const pickAxes = `xAxis={[{min:0,max:415}]} yAxis={[{min:0,max:235}]}`;
const pickSeries = `series={[{id:"a",markerSize:8,data:[{x:100,y:100},{x:300,y:200}]}]}`;

function scatterPick(
  feature: string,
  name: string,
  props: string,
  points: [number, number][],
  items: string[]
): Probe {
  return {
    ...pointClick(
      "ScatterChart",
      `${pickAxes} ${props}`,
      points,
      items.map((item) => (item === "-" ? "ready" : `scatter:${item}`)),
      `scatter-pick-${name}`
    ),
    feature: `ScatterChart.${feature}`
  };
}

function scatterChanges(
  prop: "onHighlightChange" | "onTooltipItemChange",
  option: string,
  name: string
): Probe {
  return {
    id: `x-charts-scatter-pick-${prop}-${name}`,
    feature: `ScatterChart.${prop}`,
    imports: ["useState"],
    materialImports: ["ScatterChart"],
    source: `function App(){const [log,setLog]=useState("ready");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><ScatterChart ${size} hideLegend ${pickAxes} ${pickSeries} ${option} ${prop}={item=>setLog(item?item.type+":"+item.seriesId+":"+item.dataIndex:"clear")}/><button id="outside">Outside</button><span id="log">{log}</span></div>;}`,
    steps: [
      { at: [165, 155] },
      { at: [320, 55] },
      { at: [365, 55] },
      { hover: "#outside" }
    ],
    read: (node) => node.querySelector("#log")!.textContent!,
    expected: [
      "ready",
      "scatter:a:0",
      name === "nearest" ? "scatter:a:1" : "clear",
      "scatter:a:1",
      "clear"
    ]
  };
}

function markChanges(
  chart: "PieChart" | "BarChart" | "LineChart" | "RadarChart",
  name: string,
  props: string,
  points: [number, number][],
  items: string[]
): Probe[] {
  const callbacks =
    chart === "RadarChart"
      ? ["onHighlightChange"]
      : ["onHighlightChange", "onTooltipItemChange"];
  return callbacks.map((prop) => ({
    id: `x-charts-mark-changes-${chart}-${prop}-${name}`,
    feature: `${chart}.${prop}`,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [log,setLog]=useState("ready");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props} ${prop}={item=>setLog(item?item.type+":"+item.seriesId+":"+item.dataIndex:"clear")}/><button id="outside">Outside</button><span id="log">{log}</span></div>;}`,
    steps: [...points.map((at) => ({ at })), { hover: "#outside" }],
    read: (node) => node.querySelector("#log")!.textContent!,
    expected: ["ready", ...items, "clear"]
  }));
}

const pointerSteps: [number, number][] = [
  [105, 205],
  [266, 134],
  [439, 56]
];
const axisData = `xAxis={[{id:"t",scaleType:"linear",min:0,max:415,data:[40,200,375]}]} yAxis={[{id:"v",min:0,max:235,data:[50,120,200]}]}`;
const axisValues = `series={[{id:"a",data:[3,null,7]},{id:"b",data:[1,4,8]}]}`;
const bandData = `xAxis={[{id:"t",scaleType:"band",data:["M","N","O"]}]}`;
const horizontalData = `layout="horizontal" yAxis={[{id:"v",scaleType:"band",data:["M","N","O"],reverse:true}]}`;

type CartesianChart = "BarChart" | "LineChart" | "ScatterChart";

function axisClick(
  chart: CartesianChart | "RadarChart",
  name: string,
  props: string,
  items: string[],
  points = pointerSteps
): Probe {
  return {
    id: `x-charts-axis-input-click-${chart}-${name}`,
    feature: `${chart}.onAxisClick`,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [log,setLog]=useState("ready");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props} onAxisClick={(event,item)=>setLog(item.dataIndex+":"+item.axisValue+":"+Object.keys(item.seriesValues).map(key=>key+"="+item.seriesValues[key]).join(","))}/><span id="log">{log}</span></div>;}`,
    steps: points.map((at) => ({ at })),
    read: (node) => node.querySelector("#log")!.textContent!,
    expected: ["ready", ...items]
  };
}

function axisChanges(
  chart: CartesianChart,
  name: string,
  props: string,
  items: string[],
  feature?: string
): Probe[] {
  return (
    chart === "ScatterChart"
      ? ["onTooltipAxisChange"]
      : ["onHighlightedAxisChange", "onTooltipAxisChange"]
  ).map((prop) => ({
    id: `x-charts-axis-input-${chart}-${prop}-${name}`,
    feature: `${chart}.${feature ?? prop}`,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [log,setLog]=useState("ready");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props} ${prop}={axes=>setLog(axes.length?axes.map(axis=>axis.axisId+":"+axis.dataIndex).join(","):"clear")}/><button id="outside">Outside</button><span id="log">{log}</span></div>;}`,
    steps: [...pointerSteps.map((at) => ({ at })), { hover: "#outside" }],
    read: (node) => node.querySelector("#log")!.textContent!,
    expected: ["ready", ...items, items[2] === "ready" ? "ready" : "clear"]
  }));
}

const axisRows = ["t:0,v:0", "t:1,v:1", "t:2,v:2"];
const noRows = ["ready", "ready", "ready"];
const bandRows = ["t:0", "t:1", "t:2"];
const barAxis = `${bandData} ${axisValues}`;
const lineAxis = `${axisData} ${axisValues}`;
const scatterAxis = `${axisData} ${pickSeries}`;
const offGuides = `axisHighlight={{x:"none",y:"none"}}`;

const keyboardData = {
  BarChart: `xAxis={[{data:["Sun","Mon","Tue"]}]} series={[{label:"Load",data:[4,7,8]}]}`,
  LineChart: `xAxis={[{scaleType:"point",data:["A","B","C"]}]} series={[{label:"Rate",data:[1,3,2]}]}`,
  ScatterChart: `series={[{label:"Dots",data:[{x:1,y:4},{x:3,y:7},{x:5,y:9}]}]}`,
  PieChart: `series={[{data:[{value:2,label:"Red"},{value:3,label:"Blue"},{value:5,label:"Gold"}]}]}`,
  RadarChart: `radar={{metrics:["A","B","C"],max:10}} series={[{label:"North",data:[2,3,4]}]}`
};
type KeyboardChart = keyof typeof keyboardData;

function keyboardChart(
  chart: KeyboardChart,
  name: string,
  props: string,
  keys: string[],
  feature = `${chart}.disableKeyboardNavigation`
): Probe {
  return {
    id: `x-charts-keyboard-${chart}-${name}`,
    feature,
    materialImports: [chart],
    source: `function App(){return <div id="probe"><${chart} ${size} hideLegend ${props}/><button id="after">After</button></div>;}`,
    steps: keys.map((key) => ({ key })),
    read: (node) => {
      const surface = node.querySelector(".MuiChartsLayerContainer-root")!;
      const tab = surface.querySelector('[tabindex="0"]');
      const label = tab?.getAttribute("aria-labelledby");
      const status = surface.querySelector('[role="status"]');
      const where =
        document.activeElement === node.querySelector("#after")
          ? "after"
          : surface.contains(document.activeElement)
            ? "chart"
            : "outside";
      return [
        where,
        tab?.getAttribute("role"),
        status?.getAttribute("aria-live"),
        label ? document.getElementById(label)?.textContent : ""
      ].join("/");
    },
    expected: []
  };
}

const navigation = [
  "Tab",
  "ArrowRight",
  "ArrowRight",
  "End",
  "ArrowRight",
  "Home",
  "ArrowLeft",
  "Tab"
];

function activateChart(chart: KeyboardChart, enabled: boolean): Probe {
  const callback =
    chart === "LineChart"
      ? "onLineClick"
      : chart === "RadarChart"
        ? "onMarkClick"
        : "onItemClick";
  const data = keyboardData[chart].replace("series={[{", 'series={[{id:"s",');
  const pie = chart === "PieChart";
  const type = chart.slice(0, -5).toLowerCase();
  const first = enabled ? type + ":s:0" + (pie ? ":Red:2" : "") : "ready";
  const last = enabled ? type + ":s:2" + (pie ? ":Gold:5" : "") : "ready";
  return {
    id: `x-charts-keyboard-${chart}-activation-${enabled}-item`,
    feature: `${chart}.experimentalFeatures`,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [log,setLog]=useState("ready");return <div id="probe"><${chart} ${size} hideLegend ${data} experimentalFeatures={{keyboardActivation:${enabled}}} ${chart === "ScatterChart" ? "disableHitArea" : ""} ${callback}={(event,item${pie ? ",slice" : ""})=>setLog(item.type+":"+item.seriesId+":"+item.dataIndex${pie ? '+":"+slice.label+":"+slice.formattedValue' : ""})}/><span id="log">{log}</span></div>;}`,
    steps: ["Tab", "Enter", "ArrowRight", "Enter", "End", "Space"].map((key) => ({
      key
    })),
    read: (node) => node.querySelector("#log")!.textContent!,
    expected: ["ready", "ready", "ready", "ready", first, first, last]
  };
}

const multiKeys = [
  "Tab",
  "ArrowRight",
  "ArrowRight",
  "ArrowUp",
  "ArrowUp",
  "ArrowDown",
  "PageUp",
  "PageDown",
  "Control+Home",
  "Control+End"
];
const paletteData = {
  BarChart: `series={[{label:"Sun",data:[1,3]},{label:"Moon",data:[4,2]},{label:"Fixed",data:[2,2],color:"#753159"}]}`,
  LineChart: `series={[{label:"Sun",data:[1,3],showMark:true},{label:"Moon",data:[4,2],area:true},{label:"Fixed",data:[2,2],color:"#753159"}]}`,
  PieChart: `series={[{data:[{label:"Sun",value:1},{label:"Moon",value:2},{label:"Fixed",value:3,color:"#753159"},{label:"Star",value:4}]}]}`,
  ScatterChart: `series={[{label:"Sun",data:[{x:1,y:3}]},{label:"Moon",data:[{x:4,y:2}]},{label:"Fixed",data:[{x:2,y:2}],color:"#753159"}]}`,
  RadarChart: `radar={{metrics:["A","B","C"],max:10}} series={[{label:"Sun",data:[1,3,5]},{label:"Moon",data:[4,2,6]},{label:"Fixed",data:[2,2,4],color:"#753159"}]}`
};

function paletteCases(chart: keyof typeof paletteData): Probe[] {
  const probe = (
    name: string,
    props: string,
    read: Probe["read"],
    feature = `${chart}.colors`
  ): Probe => ({
    id: `x-charts-palette-${chart}-${name}`,
    feature,
    materialImports: [chart],
    source: `function App(){return <div id="probe"><${chart} ${size} ${paletteData[chart]} ${props}/></div>;}`,
    read,
    expected: []
  });
  const dynamic = `colors={mode=>mode==="dark"?["#d65123","#af7811"]:["#113344","#434379"]}`;
  const styles: Probe["read"] = (node) => {
    const wrapper = node.querySelector(".MuiChartsLayerContainer-root")!.parentElement!;
    const style = ((globalThis as any).ziranStyle ?? getComputedStyle)(wrapper);
    return [
      style.backgroundColor,
      style.color,
      style.opacity,
      style.paddingTop,
      style.paddingRight,
      style.paddingBottom,
      style.paddingLeft,
      style.borderTopLeftRadius
    ].join("/");
  };
  return [
    {
      id: `x-charts-palette-${chart}-update`,
      feature: `${chart}.colors`,
      imports: ["useState"],
      materialImports: [chart],
      source: `function App(){const [swap,setSwap]=useState(false);return <div id="probe"><button id="switch" onClick={()=>setSwap(!swap)}>Switch</button><${chart} ${size} ${paletteData[chart]} colors={()=>swap?["#337766"]:["#445599","#ee1111"]}/></div>;}`,
      steps: ["#switch", "#switch"],
      read: drawing,
      expected: []
    },
    probe("callback-default", dynamic, drawing),
    probe("legend", dynamic, legend),
    probe(
      "sx",
      `sx={{bgcolor:"#223344",color:"#ddeeff",p:1.5,px:2,opacity:0.75,borderRadius:2}}`,
      styles,
      `${chart}.sx`
    ),
    probe(
      "sx-array",
      `sx={[{backgroundColor:"#778899",color:"#112233",padding:"3px",opacity:0.5},false,{py:1,pl:2.5,borderRadius:"5px",opacity:0.9}]}`,
      styles,
      `${chart}.sx`
    ),
    probe(
      "sx-legend",
      `slotProps={{legend:{sx:{bgcolor:"#221144",color:"#ccddee",gap:2.5,p:1,opacity:0.8}}}}`,
      (node) => {
        const list = node.querySelector("ul")!;
        const style = ((globalThis as any).ziranStyle ?? getComputedStyle)(list);
        return [
          style.backgroundColor,
          style.color,
          style.gap,
          style.paddingLeft,
          style.opacity,
          style.flexDirection
        ].join("/");
      },
      "ChartsLegend.sx"
    )
  ];
}

const tipRead: Probe["read"] = (node) =>
  [...node.querySelectorAll(".MuiChartsTooltip-table")]
    .map((table) => {
      const caption = table.querySelector("caption")?.textContent ?? "-";
      return (
        caption +
        "|" +
        [...table.querySelectorAll("tr")]
          .map((row) =>
            [
              row.getAttribute("data-series"),
              row.getAttribute("data-index"),
              row.querySelector("th")?.textContent,
              row.querySelector("td")?.textContent
            ].join(":")
          )
          .join(",")
      );
    })
    .join("/") || "closed";
const tipSeries = `series={[{id:"s",label:p=>"Load-"+p,data:[3,7,2],valueFormatter:(v,c)=>c.dataIndex+"/"+v+" kg"},{id:"t",label:"Other",data:[9,1,4]}]}`;
const tipData = {
  BarChart: `${bandData} ${tipSeries}`,
  LineChart: `${bandData} ${tipSeries}`,
  ScatterChart: `series={[{id:"s",label:"Cloud",data:[{x:3,y:4},{x:7,y:2},{x:9,y:6}]}]}`,
  PieChart: `series={[{id:"s",data:[{label:"Sun",value:2},{label:"Moon",value:3},{label:"Star",value:4}]}]}`
};

function tipProbe(
  chart: keyof typeof keyboardData,
  name: string,
  feature: string,
  props: string,
  extra: Partial<Probe> = {}
): Probe {
  return {
    id: `x-charts-tip-${chart}-${name}`,
    feature,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [row,setRow]=useState(1);return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props}/><button id="next" onClick={()=>setRow((row+1)%3)}>Next</button></div>;}`,
    read: tipRead,
    expected: [],
    ...extra
  };
}

const changeTip = { steps: ["#next", "#next", "#next"] };
const itemTip = `tooltipItem={row===1?null:{seriesId:"s",dataIndex:row}} slotProps={{tooltip:{trigger:"item"}}}`;
const axisTip = `tooltipAxis={[{axisId:"t",dataIndex:row}]}`;
const radarTip = `radar={{max:10,metrics:["Speed","Size","Price"]}} series={[{id:"s",label:"Wind",data:[8,8,8],fillArea:true}]}`;

const focusClicks: Record<KeyboardChart, [string, [number, number], [number, number]]> =
  {
    BarChart: [
      `${bandData} yAxis={[{min:0,max:10}]} series={[{id:"s",label:"Load",data:[4,7,8]}]}`,
      [270, 150],
      [408, 150]
    ],
    LineChart: [
      `xAxis={[{scaleType:"point",data:["A","B","C"]}]} yAxis={[{min:0,max:10}]} series={[{id:"s",label:"Rate",showMark:true,data:[2,5,3]}]}`,
      [272, 137],
      [127, 185]
    ],
    ScatterChart: [
      `${pickAxes} series={[{id:"s",label:"Dots",data:[{x:35,y:50},{x:200,y:100},{x:330,y:80}]}]}`,
      [265, 155],
      [100, 205]
    ],
    PieChart: [keyboardData.PieChart, [330, 190], [170, 150]],
    RadarChart: [
      `radar={{max:10,metrics:["Speed","Size","Price"]}} series={[{id:"s",label:"Wind",data:[8,7,6],fillArea:true}]}`,
      [280, 180],
      [250, 110]
    ]
  };

function clickFocus(
  chart: KeyboardChart,
  visible: boolean,
  data = focusClicks[chart],
  suffix = ""
): Probe {
  const [props, first, last] = data;
  const base = keyboardChart(
    chart,
    "click-focus-" + visible + suffix,
    props,
    [],
    `${chart}.focusItemOnClick`
  );
  return {
    ...base,
    source: `function App(){return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props} focusItemOnClick={${visible}}/><button id="after">After</button></div>;}`,
    read: (node) => {
      const surface = node.querySelector(".MuiChartsLayerContainer-root")!;
      const tab = surface.querySelector('[tabindex="0"]');
      const id = tab?.getAttribute("aria-labelledby");
      const ring = surface.querySelector(
        'rect[fill="none"][stroke-width="2"],path[stroke-width="3"][fill="transparent"]'
      );
      const box =
        ring?.localName === "rect"
          ? ["x", "y", "width", "height"]
              .map((k) => Math.round(Number(ring.getAttribute(k)) * 100) / 100)
              .join(",")
          : (ring?.getAttribute("data-index") ?? "-");
      return [
        surface.contains(document.activeElement)
          ? "chart"
          : document.activeElement === node.querySelector("#after")
            ? "after"
            : "outside",
        id ? document.getElementById(id)?.textContent : "",
        box
      ].join("/");
    },
    steps: [
      { at: first },
      { key: "ArrowRight" },
      { at: last },
      { key: "ArrowLeft" },
      { key: "Tab" }
    ]
  };
}

function clickActivation(chart: KeyboardChart, visible: boolean): Probe {
  const [props, first] = focusClicks[chart];
  const callback =
    chart === "LineChart"
      ? "onMarkClick"
      : chart === "RadarChart"
        ? "onAxisClick"
        : "onItemClick";
  return {
    ...clickFocus(chart, visible),
    id: `x-charts-keyboard-${chart}-click-focus-activate-${visible}`,
    imports: ["useState"],
    source: `function App(){const [log,setLog]=useState("ready");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props} ${chart === "ScatterChart" ? "disableHitArea" : ""} focusItemOnClick={${visible}} experimentalFeatures={{keyboardActivation:true}} ${callback}={(event,item)=>setLog(old=>old+"/"+item.dataIndex)}/><span id="log">{log}</span></div>;}`,
    steps: [{ at: first }, { key: "Enter" }, { key: "ArrowRight" }, { key: "Space" }],
    read: (node) => node.querySelector("#log")!.textContent!
  };
}

export const cases: Probe[] = [
  // Apply a minimum sample size policy, then restore the ordinary plot.
  // Compare both transitions, including the no-data overlay and axes.
  ...allCharts.map(([name]): Probe => {
    const chart = `${name}Chart` as KeyboardChart;
    const type = name.toLowerCase();
    return {
      id: `x-charts-policy-${name}`,
      feature: `${chart}.seriesConfig`,
      materialImports: [chart],
      imports: ["useState"],
      source: `function App(){
        const [restrict,setRestrict]=useState(false);
        const policy={${type}:{
          getSeriesWithDefaultValues:(s:any,i:number,colors:string[])=>({...s,id:s.id??i,color:s.color??colors[i]}),
          seriesProcessor:(group:any)=>{
            const order=group.seriesOrder.filter((id:string|number)=>group.series[id].data.length>=5);
            const series:any={};
            for(const id of order){series[id]=group.series[id];}
            return {series,seriesOrder:order,stackingGroups:[]};
          }
        }};
        return <div id="probe"><${chart} ${size} key={restrict?"filtered":"normal"} hideLegend ${keyboardData[chart]} seriesConfig={restrict?policy:undefined}/><button id="policy" onClick={()=>setRestrict(!restrict)}>Filter short series</button></div>;
      }`,
      steps: ["#policy", "#policy"],
      read: drawing,
      expected: []
    };
  }),
  ...(["BarChart", "LineChart", "ScatterChart"] as const).flatMap((chart) => {
    const [props, first, last] = focusClicks[chart];
    return [true, false].map((prevent) =>
      tipProbe(
        chart,
        `brush-${prevent}`,
        `${chart}.brushConfig`,
        `${props} brushConfig={{enabled:true,preventTooltip:${prevent}}} slotProps={{tooltip:{trigger:"item"}}}`,
        {
          steps: [
            { move: first },
            { down: true },
            { move: chart === "LineChart" ? [65, 208] : last },
            { down: false },
            { hover: "#next" }
          ]
        }
      )
    );
  }),
  // These opposite dimensions are never in the declarations. Exercise the
  // runtime JS boundary with a shared layout object and check the whole plot.
  ...(["x", "y"] as const).flatMap((dir): Probe[] => {
    const horizontal = dir === "x";
    const axisName = horizontal ? "XAxis" : "YAxis";
    const options = horizontal ? "height:55" : "width:85";
    const band = (
      prop: string,
      config: string,
      values = '["A1","A2","B1","B2"]'
    ): Probe => ({
      id: `x-charts-layout-${dir}-${prop}`,
      feature: `${axisName}.${prop}`,
      materialImports: ["BarChart"],
      source: `function App(){const axis={scaleType:"band",data:${values},${options},${config}} as const;return <div id="probe"><BarChart ${size} layout="${horizontal ? "vertical" : "horizontal"}" ${dir}Axis={[axis]} series={[{data:[2,5,4,8]}]}/></div>;}`,
      read: drawing,
      expected: []
    });
    return [
      band(horizontal ? "width" : "height", horizontal ? "width:127" : "height:93"),
      band(
        "groups",
        "groups:[{getValue:(v:string)=>v},{getValue:(v:string)=>v.slice(0,1),tickSize:17}]"
      ),
      band(
        "ordinalTimeTicks",
        'ordinalTimeTicks:["years"]',
        "[new Date(2023,10,10),new Date(2024,0,10),new Date(2024,6,10),new Date(2025,0,10)]"
      )
    ];
  }),
  ...(["BarChart", "ScatterChart"] as const).flatMap((chart) =>
    ["svg-single", "svg-batch"].map((renderer) => {
      const [props, first, last] = focusClicks[chart];
      return tipProbe(
        chart,
        `layout-${renderer}`,
        `${chart}.renderer`,
        `${props} renderer="${renderer}" slotProps={{tooltip:{trigger:"item"}}}`,
        { steps: [{ at: first }, { at: last }, { hover: "#next" }] }
      );
    })
  ),
  ...(["BarChart", "ScatterChart"] as const).flatMap((chart) =>
    ["svg-single", "svg-batch"].map((renderer) => {
      const make = chart === "BarChart" ? bars : scatters;
      return make(
        `${chart}.renderer`,
        `layout-svg-geometry-${chart}-${renderer}`,
        `${focusClicks[chart][0]} hideLegend renderer="${renderer}"`
      );
    })
  ),
  // The preview marker must not replace the main plot's marker, even when
  // the two sizes differ by an order of magnitude.
  {
    feature: "ScatterSeries.preview",
    id: "x-charts-layout-preview",
    materialImports: ["ScatterChart"],
    source: `function App(){const series={markerSize:10,preview:{markerSize:1},data:[{x:35,y:50},{x:200,y:100}]};return <div id="probe"><ScatterChart ${size} ${pickAxes} series={[series]}/></div>;}`,
    read: drawing,
    expected: []
  },
  tipProbe(
    "PieChart",
    "layout-plugins",
    "PieChart.plugins",
    `${tipData.PieChart} plugins={[]}`,
    { steps: [{ at: [330, 190] }, { at: [170, 150] }, { hover: "#next" }] }
  ),
  ...(["anchor", "position", "slots", "slotProps"] as const).map((prop) => {
    const options = {
      anchor: 'anchor:"node"',
      position: 'position:"bottom"',
      slots: 'slots:{root:"aside"}',
      slotProps: 'slotProps:{root:{"data-probe":"detail"}}'
    };
    return tipProbe(
      "BarChart",
      `layout-tip-${prop}`,
      `ChartsTooltip.${prop}`,
      focusClicks.BarChart[0],
      {
        source: `function App(){const tooltip={trigger:"item",${options[prop]}} as const;return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><BarChart ${size} hideLegend ${focusClicks.BarChart[0]} slotProps={{tooltip}}/><button id="next">Leave</button></div>;}`,
        steps: [{ at: [270, 150] }, { at: [408, 150] }, { hover: "#next" }],
        read: () => {
          const root = document.querySelector('[role="tooltip"]');
          if (!root) {
            return "closed";
          }
          const box = root.getBoundingClientRect();
          return [
            root.localName,
            root.getAttribute("data-probe"),
            root.getAttribute("data-popper-placement"),
            Math.round(box.x),
            Math.round(box.y),
            root.textContent
          ].join("/");
        }
      }
    );
  }),
  bars(
    "XAxis",
    "contract-horizontal-scale",
    axis('scaleType:"band",reverse:true,position:"top",label:"Day"')
  ),
  lines(
    "YAxis",
    "contract-vertical-scale",
    lineValues('position:"right",reverse:true,min:-2,max:8,label:"Net"')
  ),
  ...(["x", "y"] as const).map((direction): Probe => ({
    id: `x-charts-contract-${direction}-direction`,
    feature: direction === "x" ? "XAxis.axis" : "YAxis.axis",
    materialImports: ["BarChart"],
    source: `function App(){const config={axis:"${direction}", position:"${direction === "x" ? "top" : "right"}",tickSize:13,${direction === "x" ? 'data:["One","Two","Three"]' : "min:-8,max:8"}} as const;return <div id="probe"><BarChart ${size} ${two} ${direction}Axis={[config]}/></div>;}`,
    read: drawing,
    expected: []
  })),
  bars("ChartsLegend", "contract-key", `${labelled} colors={["#512345","#178954"]}`, {
    read: legendMarks
  }),
  tipProbe(
    "BarChart",
    "contract-default",
    "ChartsTooltip",
    `${bandData} ${tipSeries}`,
    { steps: [{ at: [270, 150] }, { at: [408, 150] }, { hover: "#next" }] }
  ),
  // Radar forwards these props to the surface in 9.20.0. Check the tooltip
  // during pointer movement, including whether a controlled item suppresses it.
  tipProbe(
    "RadarChart",
    "contract-listener",
    "RadarChart.disableAxisListener",
    `${radarTip} disableAxisListener slotProps={{tooltip:{trigger:"axis"}}}`,
    { steps: [{ at: [250, 110] }, { at: [280, 180] }, { hover: "#next" }] }
  ),
  tipProbe(
    "RadarChart",
    "contract-item",
    "RadarChart.tooltipItem",
    `${radarTip} tooltipItem={row===1?null:{type:"radar",seriesId:"s"}} slotProps={{tooltip:{trigger:"item"}}}`,
    { steps: [{ at: [250, 110] }, "#next", { at: [280, 180] }, { hover: "#next" }] }
  ),
  tipProbe(
    "RadarChart",
    "contract-callback",
    "RadarChart.onTooltipItemChange",
    `${radarTip} onTooltipItemChange={(item:object|null)=>setRow(item?2:0)} title={"event-"+row} slotProps={{tooltip:{trigger:"item"}}}`,
    {
      steps: [{ at: [250, 110] }, { hover: "#next" }],
      read: (node) =>
        node
          .querySelector(".MuiChartsLayerContainer-root")!
          .getAttribute("aria-label") +
        "/" +
        (document.querySelector(".MuiChartsTooltip-table")?.textContent ?? "closed")
    }
  ),
  // Read the plot on the first settled frame after each change. Waiting for
  // animation completion would make a broken skipAnimation invisible.
  ...allCharts.map(([name]) => {
    const chart = `${name}Chart` as KeyboardChart;
    const data = {
      BarChart: `${bandData} series={[{data:[row+2,7,8]}]}`,
      LineChart: `${lineNames} series={[{data:[row+2,5,1]}]}`,
      ScatterChart: `series={[{data:[{x:1,y:1},{x:3,y:row+2},{x:5,y:9}]}]}`,
      PieChart: `series={[{data:[{value:row+2},{value:3},{value:5}]}]}`,
      RadarChart: `radar={{metrics:["A","B","C"],max:10}} series={[{data:[row+2,3,4]}]}`
    };
    return tipProbe(chart, "contract-skip", `${chart}.skipAnimation`, data[chart], {
      steps: ["#next", "#next"],
      // Compare every control point at d3-path's native three decimal places.
      // Coarser rounding can split two representations of the same midpoint.
      read:
        chart === "LineChart"
          ? (node) => {
              const line = node.querySelector(".MuiLineChart-line")!;
              const path = line.getAttribute("d");
              if (!path) {
                throw new Error("Missing updated line");
              }
              return [
                line.getAttribute("stroke"),
                line.getAttribute("stroke-width"),
                ...(path.match(/[a-zA-Z]|-?\d*\.?\d+(?:e[-+]?\d+)?/gi) ?? []).map(
                  (token) =>
                    Number.isFinite(Number(token))
                      ? Math.round(Number(token) * 1000) / 1000
                      : token
                )
              ].join(" ");
            }
          : drawing
    });
  }),
  // Compare what the palette callback actually receives when the chart prop
  // disagrees with the enclosing Material theme, including fixed series colors.
  ...allCharts.map(([name, make]) => {
    const chart = `${name}Chart` as KeyboardChart;
    return make(
      `${chart}.theme`,
      `contract-theme-${name}`,
      `${paletteData[chart]} theme="dark" colors={mode=>mode==="dark"?["#d65123","#af7811"]:["#113344","#434379"]}`
    );
  }),
  ...allCharts.map(([name]): Probe => {
    const chart = `${name}Chart` as KeyboardChart;
    const [props, first, last] = focusClicks[chart];
    const callback =
      name === "Radar"
        ? "onAreaClick"
        : name === "Line"
          ? "onMarkClick"
          : "onItemClick";
    return {
      id: `x-charts-contract-ref-${name}`,
      feature: `${chart}.apiRef`,
      imports: ["useRef", "useState"],
      materialImports: [chart],
      source: `function App(){const api:{current:object|null}=useRef<object|null>(null);const [log,setLog]=useState("ready");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${props} apiRef={api} ${callback}={(event,item)=>setLog(item.type+":"+item.dataIndex+":"+(api.current===null?"null":typeof api.current))}/><span id="log">{log}</span></div>;}`,
      steps: [{ at: first }, { at: last }],
      read: (node) => node.querySelector("#log")!.textContent!,
      expected: []
    };
  }),
  clickFocus(
    "BarChart",
    true,
    [
      `${bandData} yAxis={[{min:0,max:10}]} series={[{id:"a",label:"Left",data:[4,5,6]},{id:"b",label:"Right",data:[7,8,9]}]}`,
      [303, 150],
      [105, 200]
    ],
    "-grouped"
  ),
  clickFocus(
    "LineChart",
    true,
    [
      `xAxis={[{scaleType:"point",data:["A","B","C"]}]} yAxis={[{min:0,max:10}]} series={[{id:"a",label:"Lower",data:[2,2,2]},{id:"b",label:"Upper",data:[5,5,5]}]}`,
      [272, 137],
      [181, 208]
    ],
    "-lines"
  ),
  clickFocus(
    "RadarChart",
    true,
    [
      `radar={{max:10,metrics:["Speed","Size","Price"]}} series={[{id:"a",label:"Outer",data:[9,9,9],fillArea:true},{id:"b",label:"Inner",data:[5,5,5],fillArea:true}]}`,
      [280, 180],
      [250, 60]
    ],
    "-areas"
  ),
  clickFocus(
    "PieChart",
    true,
    [keyboardData.PieChart, [20, 20], [170, 150]],
    "-outside"
  ),
  ...(Object.keys(focusClicks) as KeyboardChart[]).flatMap((chart) => [
    clickFocus(chart, true),
    clickFocus(chart, false),
    clickActivation(chart, true),
    clickActivation(chart, false),
    clickFocus(
      chart,
      true,
      [
        focusClicks[chart][0] + " disableKeyboardNavigation",
        focusClicks[chart][1],
        focusClicks[chart][2]
      ],
      "-disabled"
    )
  ]),
  ...[
    [-10000, 10000, 1, 6],
    [-0.5, 0.5, 1, 5],
    [-100, 10, 2, 8],
    [0, 100, 1, 10],
    [-100, 0, 1, 10],
    [1, 100, 5, 5],
    [-0.5, 0.5, 0.1, 6]
  ].map(([min, max, c, ticks]) =>
    lines(
      "XAxis.constant",
      `symlog-domain-${min}-${max}-${c}`,
      `xAxis={[{scaleType:"symlog",constant:${c},min:${min},max:${max},data:[${min},${max}],tickNumber:${ticks}}]} grid={{vertical:true}} series={[{data:[1,2]}]}`
    )
  ),
  scatters(
    "YAxis.constant",
    "symlog-scatter",
    `xAxis={[{scaleType:"symlog",constant:4,min:-100,max:100}]} yAxis={[{scaleType:"symlog",constant:2,min:-100,max:100}]} series={[{data:[{x:-50,y:75},{x:0,y:-20},{x:3,y:1}]}]}`
  ),
  axisClick(
    "LineChart",
    "symlog",
    `xAxis={[{id:"s",scaleType:"symlog",constant:3,min:-100,max:100,data:[-100,-50,-20,-10,-5,-1,0,1,5,10,20,50,100]}]} series={[{id:"a",data:[1,2,3,4,5,6,7,8,9,10,11,12,13]}]}`,
    ["1:-50:a=2", "6:0:a=7", "11:50:a=12"]
  ),
  ...Object.entries({
    descending: [15, 10, 9, 5],
    unordered: [5, 10, 11, 15],
    duplicates: [5, 11, 11, 17]
  }).map(([order, rows]) => {
    const data = Array.from({ length: 21 }, (_, i) =>
      order === "descending"
        ? 100 - i * 10
        : order === "unordered" && i === 2
          ? 35
          : order === "duplicates"
            ? Math.floor(i / 2) * 20 - 100
            : i * 10 - 100
    );
    return pointClick(
      "LineChart",
      `xAxis={[{scaleType:"symlog",constant:4,min:-100,max:100,data:[${data}]}]} yAxis={[{min:0,max:10}]} series={[{id:"line",data:Array(21).fill(5),showMark:false,curve:"linear"}]}`,
      [
        [105, 137],
        [251, 137],
        [350, 137],
        [440, 137]
      ],
      rows.map((row) => `line:line:${row}`),
      `symlog-${order}`,
      "onLineClick"
    );
  }),
  ...[0.25, 1, 10].flatMap((c) => [
    lines(
      "XAxis.constant",
      `symlog-x-${c}`,
      `xAxis={[{id:"s",scaleType:"symlog",constant:${c},min:-100,max:100,data:[-100,-10,-1,0,1,10,100],tickNumber:6,reverse:${c === 10}}]} grid={{vertical:true}} highlightedAxis={[{axisId:"s",dataIndex:4}]} series={[{data:[1,2,4,2,3,4,1],curve:"linear"}]}`
    ),
    bars(
      "YAxis.constant",
      `symlog-y-${c}`,
      `xAxis={[{data:["A","B","C","D","E"]}]} yAxis={[{scaleType:"symlog",constant:${c},min:-100,max:100,tickNumber:4,reverse:${c === 0.25}}]} grid={{horizontal:true}} series={[{data:[-90,-1,0,1,90]}]}`
    )
  ]),
  lines(
    "YAxis.constant",
    "symlog-interval",
    `yAxis={[{scaleType:"symlog",constant:5,min:-50,max:200,tickInterval:[-50,-5,0,5,100],valueFormatter:v=>"Y"+v}]} series={[{data:[-50,-5,0,5,100],area:true,curve:"linear"}]}`
  ),
  ...[false, true].map((reverse) =>
    pointClick(
      "LineChart",
      `xAxis={[{scaleType:"symlog",constant:3,min:-100,max:100,data:[-100,-80,-60,-40,-20,-10,-5,-1,0,1,5,10,20,40,60,80,100],reverse:${reverse}}]} yAxis={[{min:0,max:10}]} series={[{id:"level",data:Array(17).fill(5),showMark:false,curve:"linear"}]}`,
      [
        [104, 137],
        [200, 137],
        [270, 137],
        [353, 137],
        [449, 137]
      ],
      (reverse ? [13, 10, 8, 5, 2] : [3, 6, 8, 11, 14]).map(
        (row) => `line:level:${row}`
      ),
      `symlog-${reverse}`,
      "onLineClick"
    )
  ),
  tipProbe(
    "RadarChart",
    "axis-click",
    "ChartsTooltip.trigger",
    `${radarTip} title={"clicked"+row} onAxisClick={(e,a)=>setRow(a.dataIndex)} slotProps={{tooltip:{trigger:"axis"}}}`,
    {
      steps: [{ at: [250, 110] }, { at: [280, 180] }, { hover: "#next" }],
      read: (node) =>
        node
          .querySelector(".MuiChartsLayerContainer-root")!
          .getAttribute("aria-label") +
        "/" +
        (node.querySelector(".MuiChartsTooltip-table")?.textContent ?? "-")
    }
  ),
  tipProbe(
    "BarChart",
    "filter",
    "BarChart.tooltipAxis",
    `${bandData} series={[{id:"a",label:"A",data:[null,5,10]},{id:"b",label:"B",data:[3,6,9],valueFormatter:(v,c)=>c.dataIndex===1?null:"b"+v},{id:"c",label:"C",data:[10,22,11]}]} hiddenItems={[{seriesId:"c"}]} ${axisTip}`,
    changeTip
  ),
  tipProbe(
    "PieChart",
    "format",
    "PieChart.tooltipItem",
    `series={[{id:"s",sortingValues:"desc",data:[{label:p=>"Sun-"+p,value:2},{label:"Moon",value:3},{label:"Star",value:4}],valueFormatter:(v,c)=>c.dataIndex+"/"+v.index+"/"+v.label+"/"+v.value}]} ${itemTip}`,
    changeTip
  ),
  tipProbe(
    "RadarChart",
    "format",
    "ChartsTooltip.trigger",
    `radar={{max:10,metrics:[{name:"A"},"B","C"],labelFormatter:(v,c)=>c.location+v}} series={[{id:"s",label:p=>"Wind-"+p,data:[9,8,6],fillArea:true,valueFormatter:(v,c)=>c.dataIndex+"/"+v}]} slotProps={{tooltip:{trigger:"item"}}}`,
    { steps: [{ at: [250, 110] }, { hover: "#next" }] }
  ),
  tipProbe(
    "LineChart",
    "multi",
    "LineChart.tooltipAxis",
    `xAxis={[{id:"t",data:["A","B","C"],scaleType:"point"},{id:"u",data:["L","M","N"],scaleType:"point"}]} series={[{id:"s",label:"Load",data:[1,2,3]},{id:"r",label:"Rate",data:[9,8,7],xAxisId:"u"}]} tooltipAxis={[{axisId:"t",dataIndex:row},{axisId:"u",dataIndex:2-row}]}`,
    changeTip
  ),
  ...(["x", "y"] as const).flatMap((dim) => {
    const axis = `${dim === "y" ? 'layout="horizontal" ' : ""}${dim}Axis={[{id:"t",scaleType:"band",data:["A","B","C"],valueFormatter:(v,c)=>c.location+v,`;
    const name = dim.toUpperCase() + "Axis";
    return [
      tipProbe(
        "BarChart",
        dim + "-hide",
        name + ".hideTooltip",
        `${axis}hideTooltip:row===2}]} ${tipSeries} ${axisTip}`,
        changeTip
      ),
      tipProbe(
        "BarChart",
        dim + "-ignore",
        name + ".ignoreTooltip",
        `${axis}ignoreTooltip:row===2}]} ${tipSeries} slotProps={{tooltip:{trigger:"axis"}}}`,
        { steps: [{ at: [150, 125] }, "#next", { at: [150, 125] }, { hover: "#next" }] }
      )
    ];
  }),
  tipProbe(
    "LineChart",
    "sort",
    "ChartsTooltip.sort",
    `dataset={[{day:"M",a:2,b:2},{day:"N",a:12,b:-5},{day:"O",a:3,b:10}]} xAxis={[{id:"t",dataKey:"day",scaleType:"point"}]} series={[{id:"a",dataKey:"a",label:"A",valueFormatter:v=>"z"+v},{id:"b",dataKey:"b",label:"B"},{id:"c",label:"C",data:[-1,0,3]}]} ${axisTip} slotProps={{tooltip:{sort:row===1?"asc":row===2?"desc":"none"}}}`,
    changeTip
  ),
  tipProbe(
    "BarChart",
    "classes",
    "ChartsTooltip.classes",
    `${tipData.BarChart} ${axisTip} slotProps={{tooltip:{classes:{root:"trt",paper:"tpp",table:"ttb",row:"trw",cell:"tcl",labelCell:"tlb",valueCell:"tvl",mark:"tmk",markContainer:"tmc"}}}}`,
    {
      read: (node) =>
        ["trt", "tpp", "ttb", "trw", "tcl", "tlb", "tvl", "tmk", "tmc"]
          .map((c) =>
            [...node.querySelectorAll("." + c)].map((el) => el.tagName).join(",")
          )
          .join("/")
    }
  ),
  tipProbe(
    "ScatterChart",
    "format",
    "ScatterSeries.valueFormatter",
    `series={[{id:"s",label:"Cloud",data:[{x:1,y:9},{x:4,y:3},{x:2,y:8}],valueFormatter:(v,c)=>c.dataIndex+" -> "+v.x+"/"+v.y}]} ${itemTip}`,
    changeTip
  ),
  tipProbe(
    "LineChart",
    "trigger",
    "ChartsTooltip.trigger",
    `${tipData.LineChart} ${axisTip} tooltipItem={{seriesId:"s",dataIndex:0}} slotProps={{tooltip:{trigger:row===2?"item":row===0?"none":"axis"}}}`,
    changeTip
  ),
  ...(Object.keys(tipData) as (keyof typeof tipData)[]).map((chart) =>
    tipProbe(
      chart,
      "controlled-item",
      `${chart}.tooltipItem`,
      `${tipData[chart]} ${itemTip}`,
      changeTip
    )
  ),
  ...(["BarChart", "LineChart"] as const).map((chart) =>
    tipProbe(
      chart,
      "controlled-axis",
      `${chart}.tooltipAxis`,
      `${tipData[chart]} ${axisTip}`,
      changeTip
    )
  ),
  tipProbe(
    "ScatterChart",
    "controlled-axis",
    "ScatterChart.tooltipAxis",
    `xAxis={[{id:"t",data:[3,7,9]}]} ${tipData.ScatterChart} ${axisTip} slotProps={{tooltip:{trigger:"axis"}}}`,
    changeTip
  ),
  tipProbe(
    "RadarChart",
    "item-hover",
    "ChartsTooltip.trigger",
    `${radarTip} slotProps={{tooltip:{trigger:"item"}}}`,
    {
      steps: [{ at: [250, 110] }, { hover: "#next" }],
      expected: ["closed", "Wind|s::Speed:8,s::Size:8,s::Price:8", "closed"]
    }
  ),
  tipProbe(
    "RadarChart",
    "axis-hover",
    "ChartsTooltip.trigger",
    `${radarTip} slotProps={{tooltip:{trigger:"axis"}}}`,
    {
      steps: [{ at: [250, 110] }, { at: [280, 180] }, { hover: "#next" }],
      expected: ["closed", "Speed|s::Wind:8", "Size|s::Wind:8", "closed"]
    }
  ),

  {
    id: "x-charts-axis-input-combined-RadarChart",
    feature: "RadarChart.onAxisClick",
    imports: ["useState"],
    materialImports: ["RadarChart"],
    source: `function App(){const [axis,setAxis]=useState("-");const [item,setItem]=useState("-");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><RadarChart ${size} hideLegend radar={{max:10,metrics:["A","B","C","D"]}} series={[{id:"wind",data:[8,8,8,8],fillArea:true}]} onAxisClick={(event,a)=>setAxis(String(a.axisValue))} onAreaClick={(event,i)=>setItem("area"+i.dataIndex)} onMarkClick={(event,i)=>setItem("mark"+i.dataIndex)}/><span id="log">{axis+"/"+item}</span></div>;}`,
    steps: [{ at: [250, 110] }, { at: [346, 150] }, { at: [250, 265] }],
    read: (node) => node.querySelector("#log")!.textContent!,
    expected: ["-/-", "A/area0", "B/mark1", "C/mark1"]
  },
  ...markChanges(
    "LineChart",
    "hidden",
    `hiddenItems={[{seriesId:"gone"}]} yAxis={[{min:0,max:10}]} series={[{id:"kept",showMark:true,data:[5,5,5]},{id:"gone",data:[8,8,8],area:true,showMark:true}]}`,
    [
      [272, 137],
      [272, 67],
      [160, 137]
    ],
    ["line:kept:1", "clear", "line:kept:undefined"]
  ),
  ...markChanges(
    "LineChart",
    "reverse",
    `xAxis={[{scaleType:"linear",min:0,max:415,reverse:true,data:[40,200,375]}]} yAxis={[{min:0,max:235}]} series={[{id:"s",showMark:true,data:[50,120,200]}]}`,
    [
      [440, 205],
      [280, 135],
      [105, 55]
    ],
    ["line:s:0", "line:s:1", "line:s:2"]
  ),
  ...markChanges(
    "LineChart",
    "unordered",
    `xAxis={[{scaleType:"linear",min:0,max:415,data:[40,375,200]}]} yAxis={[{min:0,max:235}]} series={[{id:"s",shape:"diamond",showMark:true,data:[50,200,120]}]}`,
    [
      [105, 205],
      [265, 135],
      [440, 55]
    ],
    ["line:s:0", "line:s:2", "line:s:1"]
  ),
  ...markChanges(
    "LineChart",
    "filtered",
    `yAxis={[{min:0,max:10}]} series={[{id:"s",showMark:item=>item.index===1&&item.value===5&&item.x>270&&item.y<140,data:[5,5,5]}]}`,
    [
      [272, 137],
      [180, 137],
      [272, 137]
    ],
    ["line:s:1", "line:s:undefined", "line:s:1"]
  ),
  {
    ...axisClick(
      "RadarChart",
      "keyboard",
      `experimentalFeatures={{keyboardActivation:true}} radar={{max:10,metrics:["A","B","C"]}} series={[{id:"s",data:[8,6,4]}]}`,
      ["ready", "ready", "0:A:s=8", "0:A:s=8", "2:C:s=4"]
    ),
    steps: ["Tab", "ArrowRight", "Enter", "End", "Space"].map((key) => ({ key }))
  },
  ...markChanges(
    "LineChart",
    "rows",
    `yAxis={[{min:0,max:10}]} series={[{id:"trend",data:[1,null,5,8,6],showMark:true}]}`,
    [
      [272, 137],
      [376, 67],
      [410, 230],
      [272, 137]
    ],
    ["line:trend:2", "line:trend:3", "clear", "line:trend:2"]
  ),
  ...markChanges(
    "LineChart",
    "gap",
    `yAxis={[{min:0,max:10}]} series={[{id:"spans",data:[5,5,null,5,5],showMark:false}]}`,
    [
      [100, 137],
      [272, 137],
      [452, 137]
    ],
    ["line:spans:undefined", "clear", "line:spans:undefined"]
  ),
  ...markChanges(
    "LineChart",
    "layers",
    `yAxis={[{min:0,max:10}]} series={[{id:"ridge",data:[8,8,8],area:true},{id:"valley",data:[3,3,3],area:true}]}`,
    [
      [160, 200],
      [390, 110],
      [310, 40],
      [120, 165]
    ],
    ["line:valley:undefined", "line:ridge:undefined", "clear", "line:ridge:undefined"]
  ),
  ...markChanges(
    "LineChart",
    "overlap",
    `yAxis={[{min:0,max:10}]} series={[{id:"first",data:[5,5,5],showMark:true},{id:7,data:[1,5,6],showMark:true,shape:"square"}]}`,
    [
      [272, 137],
      [150, 137],
      [272, 137]
    ],
    ["line:7:1", "line:first:undefined", "line:7:1"]
  ),
  ...markChanges(
    "RadarChart",
    "polygons",
    `radar={{max:10,metrics:["A","B","C","D"]}} series={[{id:"outer",data:[8,8,8,8],fillArea:true},{id:"inner",data:[4,4,4,4]}]}`,
    [
      [250, 110],
      [320, 150],
      [400, 150],
      [250, 170]
    ],
    ["radar:inner:undefined", "radar:outer:undefined", "clear", "radar:inner:undefined"]
  ),
  ...markChanges(
    "RadarChart",
    "rotated",
    `radar={{startAngle:90,max:10,metrics:["A","B","C","D"]}} series={[{id:4,data:[8,8,8,8],hideMark:true}]}`,
    [
      [295, 140],
      [400, 130],
      [248, 106]
    ],
    ["radar:4:undefined", "clear", "radar:4:undefined"]
  ),
  axisClick(
    "RadarChart",
    "spokes",
    `radar={{max:10,metrics:["A","B","C","D"]}} series={[{id:"s",data:[8,6,4,2]},{id:"t",data:[2,3,4,5]}]}`,
    ["0:A:s=8,t=2", "1:B:s=6,t=3", "2:C:s=4,t=4", "3:D:s=2,t=5"],
    [
      [250, 110],
      [291, 150],
      [250, 196],
      [202, 150]
    ]
  ),
  axisClick(
    "RadarChart",
    "rotated",
    `radar={{startAngle:90,max:10,metrics:[{name:"One"},"Two","Three","Four"]}} series={[{id:4,data:[8,6,4,2]}]}`,
    ["0:One:4=8", "1:Two:4=6", "3:Four:4=2"],
    [
      [295, 140],
      [248, 188],
      [248, 106]
    ]
  ),

  ...(["X", "Y"] as const).flatMap((axis) =>
    [true, false].map((layered) =>
      bars(
        `${axis}Axis.sx`,
        `palette-axis-${axis}-${layered}`,
        `${axis.toLowerCase()}Axis={[{${axis === "X" ? 'data:["a","b","c"],' : ""}sx:${layered ? '[{opacity:0.2,color:"#ff0000"},false,{opacity:0.65,color:"#221144"}]' : '{opacity:0.4,color:"#346789"}'}}]} series={[{data:[4,7,3]}]}`,
        {
          read: (node) =>
            [...node.querySelectorAll(".MuiChartsAxis-root")]
              .map((el) => {
                const css = ((globalThis as any).ziranStyle ?? getComputedStyle)(el);
                const direction = el.classList.contains("MuiChartsAxis-directionX")
                  ? "X"
                  : "Y";
                return (
                  direction +
                  "/" +
                  css.opacity +
                  (css.opacity === "1" ? "" : "/" + css.color)
                );
              })
              .sort()
              .join("|"),
          expected: [
            ["X", "Y"]
              .map(
                (d) =>
                  d +
                  "/" +
                  (d !== axis
                    ? "1"
                    : layered
                      ? "0.65/rgb(34, 17, 68)"
                      : "0.4/rgb(52, 103, 137)")
              )
              .join("|")
          ]
        }
      )
    )
  ),
  ...(Object.keys(paletteData) as (keyof typeof paletteData)[]).flatMap(paletteCases),
  ...(Object.keys(keyboardData) as KeyboardChart[]).flatMap((chart) => [
    activateChart(chart, true),
    activateChart(chart, false)
  ]),
  ...(["BarChart", "LineChart"] as const).flatMap((chart) => [
    keyboardChart(
      chart,
      "formatter",
      `xAxis={[{data:["A","B","C"],scaleType:"band",valueFormatter:(v,c)=>c.location+"/"+v}]} series={[{label:place=>"Load-"+place,data:[2,null,8],valueFormatter:(v,c)=>c.dataIndex+"/"+v+" kg"}]}`,
      navigation,
      `${chart.slice(0, -5)}Series.valueFormatter`
    ),
    keyboardChart(
      chart,
      "dataset",
      `dataset={[{day:"Mon",n:12},{day:"Tue",n:7},{day:"Wed",n:4}]} xAxis={[{dataKey:"day",scaleType:"band",valueFormatter:v=>"Day "+v}]} series={[{label:"Watts",dataKey:"n",valueFormatter:(v,c)=>c.dataIndex+"/"+v}]}`,
      navigation,
      `${chart.slice(0, -5)}Series.valueFormatter`
    ),
    keyboardChart(
      chart,
      "series",
      `series={[{id:"a",label:"A",data:[1,2,3]},{id:"b",label:"B",data:[4,5,6]},{id:"c",label:"C",data:[7,8,9]}]} hiddenItems={[{seriesId:"b"}]}`,
      multiKeys
    ),
    keyboardChart(
      chart,
      "missing",
      `series={[{label:"A",data:[1]},{label:"B",data:[4,5,6]}]} localeText={{a11yConnector:" / ",a11yNoValue:"missing"}}`,
      multiKeys
    )
  ]),
  keyboardChart(
    "BarChart",
    "horizontal",
    `layout="horizontal" yAxis={[{data:["A","B","C"],valueFormatter:v=>"Group "+v}]} series={[{label:"Volume",data:[5,7,9],valueFormatter:(v,c)=>c.dataIndex+"/"+v}]}`,
    navigation,
    "BarSeries.valueFormatter"
  ),
  keyboardChart(
    "RadarChart",
    "formatter",
    `radar={{metrics:["Speed","Price","Size"],max:10,labelFormatter:(v,c)=>c.location+"/"+v}} series={[{label:"West",data:[2,3,4],valueFormatter:(v,c)=>c.dataIndex+"/"+v}]}`,
    navigation,
    "RadarSeries.valueFormatter"
  ),
  keyboardChart(
    "RadarChart",
    "series",
    `radar={{metrics:["Speed","Price","Size"],max:10}} series={[{label:"West",data:[2,3,4],valueFormatter:v=>v+" kg"},{label:"East",data:[4,6,8],valueFormatter:v=>v+" g"}]}`,
    multiKeys,
    "RadarSeries.valueFormatter"
  ),
  keyboardChart(
    "ScatterChart",
    "coordinates",
    `xAxis={[{valueFormatter:(v,c)=>c.location+"/"+v}]} yAxis={[{valueFormatter:v=>v+" m"}]} ${keyboardData.ScatterChart}`,
    navigation
  ),
  keyboardChart(
    "PieChart",
    "formatter",
    `series={[{data:[{label:place=>"A-"+place,value:1},{label:"B",value:2},{label:"C",value:5}],valueFormatter:(d,c)=>d.index+"/"+c.dataIndex+"/"+d.value}]}`,
    navigation,
    "PieSeries.valueFormatter"
  ),
  keyboardChart(
    "PieChart",
    "hidden",
    `hiddenItems={[{seriesId:"s",dataIndex:1}]} series={[{id:"s",data:[{label:"A",value:1},{label:"B",value:2},{label:"C",value:5}]}]}`,
    navigation
  ),

  ...(Object.keys(keyboardData) as KeyboardChart[]).flatMap((chart) => [
    keyboardChart(chart, "default", keyboardData[chart], navigation),
    keyboardChart(
      chart,
      "disabled",
      `disableKeyboardNavigation ${keyboardData[chart]}`,
      ["Tab", "ArrowRight"]
    ),
    keyboardChart(
      chart,
      "enabled",
      `disableKeyboardNavigation={false} ${keyboardData[chart]}`,
      ["Tab", "End", "ArrowLeft", "Home"]
    )
  ]),

  ...(["BarChart", "ScatterChart"] as const).map((chart): Probe => ({
    id: `x-charts-axis-input-combined-${chart}`,
    feature: `${chart}.onAxisClick`,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [axis,setAxis]=useState("-");const [item,setItem]=useState("-");return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${chart === "BarChart" ? `${bandData} yAxis={[{min:0,max:10}]} series={[{id:"a",data:[8,8,8]}]}` : scatterAxis} onItemClick={(event,i)=>setItem(i.seriesId+":"+i.dataIndex)} onAxisClick={(event,a)=>setAxis("row"+a.dataIndex)}/><span id="log">{axis+"/"+item}</span></div>;}`,
    steps: [{ at: [140, 150] }, { at: [420, 100] }],
    read: (node) => node.querySelector("#log")!.textContent!,
    expected: ["-/-", "row0/a:0", chart === "BarChart" ? "row2/a:2" : "row2/a:1"]
  })),
  ...(["ascending", "descending", "unsorted"] as const).map((name) => {
    const data = Array.from({ length: 20 }, (_, i) => Math.floor(i / 2) * 40);
    if (name === "descending") {
      data.reverse();
    }
    if (name === "unsorted") {
      [data[3], data[17]] = [data[17], data[3]];
    }
    const values = Array.from({ length: 20 }, (_, i) => i + 1);
    const candidates = [-20, 20, 40, 61, 179, 180, 320, 390];
    const expected = candidates.map((value) => {
      const nearest = [...new Set(data)].sort(
        (a, b) => Math.abs(value - a) - Math.abs(value - b) || b - a
      )[0];
      const row = data.lastIndexOf(nearest);
      return `${row}:${nearest}:a=${row + 1}`;
    });
    return axisClick(
      "LineChart",
      name,
      `xAxis={[{id:"time",scaleType:"linear",min:0,max:415,data:${JSON.stringify(data)}}]} series={[{id:"a",data:${JSON.stringify(values)},showMark:false}]}`,
      expected,
      candidates.map((x) => [65 + x, 100])
    );
  }),
  axisClick(
    "BarChart",
    "dataset",
    `dataset={[{k:"A",a:8},{k:"B",a:2},{k:"C",a:4}]} xAxis={[{id:"k",dataKey:"k"}]} series={[{id:"a",dataKey:"a"}]}`,
    ["0:A:a=8", "1:B:a=2", "2:C:a=4"]
  ),
  axisClick(
    "LineChart",
    "secondary",
    `xAxis={[{id:"t",scaleType:"point",data:["A","B","C"]},{id:"other",scaleType:"point",data:["X","Y","Z"]}]} series={[{id:"a",xAxisId:"t",data:[2,3,4]},{id:"b",xAxisId:"other",data:[8,5,9]}]}`,
    ["0:A:a=2", "1:B:a=3", "2:C:a=4"]
  ),
  axisClick(
    "ScatterChart",
    "vertical",
    `xAxis={[{min:0,max:415}]} yAxis={[{id:"v",min:0,max:235,data:[50,120,200]}]} ${pickSeries}`,
    ["0:50:", "1:120:", "2:200:"]
  ),
  axisClick("ScatterChart", "disabled", `disableAxisListener ${scatterAxis}`, [
    "0:40:",
    "1:200:",
    "2:375:"
  ]),
  ...axisChanges(
    "LineChart",
    "secondary",
    `xAxis={[{id:"t",scaleType:"point",data:["A","B","C"]},{id:"r",scaleType:"point",data:["X","Y","Z"],reverse:true}]} ${axisValues}`,
    ["t:0,r:2", "t:1,r:1", "t:2,r:0"]
  ),
  ...axisChanges(
    "LineChart",
    "log",
    `xAxis={[{id:"l",scaleType:"log",min:1,max:1000,data:[1,10,100,1000]}]} ${axisValues}`,
    ["l:0", "l:1", "l:2"]
  ),
  ...axisChanges("BarChart", "default", axisValues, [
    "DEFAULT_X_AXIS_KEY:0",
    "DEFAULT_X_AXIS_KEY:1",
    "DEFAULT_X_AXIS_KEY:2"
  ]),
  ...axisChanges(
    "BarChart",
    "controlled",
    `highlightedAxis={[{axisId:"t",dataIndex:1}]} ${barAxis}`,
    bandRows
  ),
  ...(["BarChart", "LineChart"] as const).flatMap((chart) =>
    [false, true].map((controlled): Probe => ({
      id: `x-charts-axis-input-guide-${chart}-${controlled}`,
      feature: `${chart}.axisHighlight`,
      materialImports: [chart],
      source: `function App(){return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${barAxis} ${controlled ? 'highlightedAxis={[{axisId:"t",dataIndex:1}]}' : ""}/><button id="outside">Outside</button></div>;}`,
      steps: [...pointerSteps.map((at) => ({ at })), { hover: "#outside" }],
      read: drawing,
      expected: []
    }))
  ),

  axisClick("BarChart", "band", barAxis, [
    "0:M:a=3,b=1",
    "1:N:a=null,b=4",
    "2:O:a=7,b=8"
  ]),
  axisClick("BarChart", "horizontal", `${horizontalData} ${axisValues}`, [
    "0:M:a=3,b=1",
    "1:N:a=null,b=4",
    "2:O:a=7,b=8"
  ]),
  axisClick("LineChart", "linear", lineAxis, [
    "0:40:a=3,b=1",
    "1:200:a=null,b=4",
    "2:375:a=7,b=8"
  ]),
  axisClick("ScatterChart", "xy", scatterAxis, ["0:40:", "1:200:", "2:375:"]),
  axisClick("ScatterChart", "no-data", `${pickAxes} ${pickSeries}`, noRows),
  ...axisChanges("BarChart", "band", barAxis, bandRows),
  ...axisChanges("BarChart", "horizontal", `${horizontalData} ${axisValues}`, [
    "v:0",
    "v:1",
    "v:2"
  ]),
  ...axisChanges("LineChart", "linear", lineAxis, axisRows),
  ...axisChanges("ScatterChart", "xy", scatterAxis, axisRows),
  ...axisChanges(
    "ScatterChart",
    "off",
    `disableAxisListener ${scatterAxis}`,
    noRows,
    "disableAxisListener"
  ),
  ...(["BarChart", "LineChart"] as const).flatMap((chart) => [
    ...axisChanges(
      chart,
      "explicit",
      `disableAxisListener ${barAxis}`,
      bandRows,
      "disableAxisListener"
    ),
    ...axisChanges(
      chart,
      "off",
      `${offGuides} ${barAxis}`,
      noRows,
      "disableAxisListener"
    ),
    ...axisChanges(
      chart,
      "trigger",
      `${offGuides} slotProps={{tooltip:{trigger:"axis"}}} ${barAxis}`,
      bandRows,
      "disableAxisListener"
    )
  ]),
  ...(["x", "y", "both", "none"] as const).map((mode): Probe => ({
    id: `x-charts-axis-input-scatter-guide-${mode}`,
    feature: "ScatterChart.axisHighlight",
    materialImports: ["ScatterChart"],
    source: `function App(){return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><ScatterChart ${size} hideLegend ${scatterAxis} axisHighlight={{x:"${mode === "both" || mode === "x" ? "line" : "none"}",y:"${mode === "both" || mode === "y" ? "line" : "none"}"}}/><button id="outside">Outside</button></div>;}`,
    steps: [...pointerSteps.map((at) => ({ at })), { hover: "#outside" }],
    read: drawing,
    expected: []
  })),

  ...(["PieChart", "BarChart"] as const).flatMap((chart) =>
    [false, true].map((controlled): Probe => {
      const pie = chart === "PieChart";
      const data = pie ? "[{value:1},{value:1}]" : "[8,7]";
      const axis = pie ? "" : "yAxis={[{min:0,max:10}]}";
      const selection = controlled
        ? 'highlightedItem={{seriesId:"a",dataIndex:1}}'
        : "";
      return {
        id: `x-charts-mark-changes-${chart}-scope-${controlled}`,
        feature: pie ? "PieSeries.highlightScope" : "BarSeries.highlightScope",
        materialImports: [chart],
        source: `function App(){return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><${chart} ${size} hideLegend ${axis} ${selection} series={[{id:"a",highlightScope:{highlight:"item",fade:"global"},data:${data}}]}/><button id="outside">Outside</button></div>;}`,
        steps: [
          { at: pie ? [330, 130] : [155, 180] },
          { at: pie ? [170, 130] : [390, 180] },
          { hover: "#outside" }
        ],
        read: emphasis,
        expected: []
      };
    })
  ),
  ...markChanges(
    "PieChart",
    "rotated",
    `series={[{id:"m",startAngle:90,endAngle:450,data:Array.from({length:8},()=>({value:1}))}]}`,
    [
      [320, 175],
      [215, 220],
      [180, 125],
      [285, 80]
    ],
    ["pie:m:0", "pie:m:2", "pie:m:4", "pie:m:6"]
  ),
  ...markChanges(
    "BarChart",
    "stack",
    `yAxis={[{min:0,max:10}]} series={[{id:"low",stack:"s",data:[3,5]},{id:"high",stack:"s",data:[4,1]}]}`,
    [
      [150, 220],
      [150, 130],
      [380, 60],
      [380, 120]
    ],
    ["bar:low:0", "bar:high:0", "clear", "bar:high:1"]
  ),
  ...markChanges(
    "PieChart",
    "sorted",
    `hiddenItems={[{seriesId:"p",dataIndex:2}]} series={[{${orderedPie},sortingValues:"asc"}]}`,
    [
      [280, 100],
      [300, 180],
      [250, 150],
      [190, 150]
    ],
    ["pie:p:1", "pie:p:3", "clear", "pie:p:0"]
  ),
  ...markChanges(
    "PieChart",
    "reverse",
    `series={[{id:"rim",startAngle:0,endAngle:-270,innerRadius:55,outerRadius:115,cornerRadius:6,paddingAngle:4,data:[{value:1},{value:1},{value:1}]}]}`,
    [
      [190, 90],
      [190, 210],
      [310, 90],
      [310, 210]
    ],
    ["pie:rim:0", "pie:rim:1", "clear", "pie:rim:2"]
  ),
  ...markChanges(
    "PieChart",
    "rings",
    `series={[{id:"inner",outerRadius:48,data:[{value:1}]},{id:"outer",innerRadius:64,outerRadius:115,data:[{value:1},{value:1}]}]}`,
    [
      [280, 150],
      [306, 150],
      [340, 150],
      [160, 150]
    ],
    ["pie:inner:0", "clear", "pie:outer:0", "pie:outer:1"]
  ),
  ...markChanges(
    "BarChart",
    "vertical",
    `yAxis={[{min:0,max:10}]} series={[{id:"a",data:[8,null,6]}]}`,
    [
      [135, 150],
      [270, 190],
      [411, 180]
    ],
    ["bar:a:0", "clear", "bar:a:2"]
  ),
  ...markChanges(
    "BarChart",
    "rounded",
    `borderRadius={10} yAxis={[{min:0,max:10}]} series={[{id:"a",data:[8,6]},{id:"b",data:[5,9]}]}`,
    [
      [120, 170],
      [215, 170],
      [215, 60],
      [425, 120]
    ],
    ["bar:a:0", "bar:b:0", "clear", "bar:b:1"]
  ),
  ...markChanges(
    "BarChart",
    "horizontal",
    `layout="horizontal" xAxis={[{min:0,max:10}]} series={[{id:7,data:[8,4]}]}`,
    [
      [130, 70],
      [350, 185],
      [135, 185]
    ],
    ["bar:7:0", "clear", "bar:7:1"]
  ),

  ...[false, true].map((controlled) => ({
    id: `x-charts-scatter-pick-highlight-${controlled}`,
    feature: "ScatterSeries.highlightScope",
    materialImports: ["ScatterChart"],
    source: `function App(){return <div id="probe" style={{position:"absolute",left:0,top:0,width:500}}><ScatterChart ${size} hideLegend ${pickAxes} ${controlled ? 'highlightedItem={{type:"scatter",seriesId:"a",dataIndex:1}}' : ""} series={[{id:"a",highlightScope:{highlight:"item",fade:"global"},markerSize:10,data:[{x:100,y:100},{x:300,y:200}]}]}/><button id="outside">Outside</button></div>;}`,
    steps: [
      { at: [125, 190] as [number, number] },
      { at: [310, 75] as [number, number] },
      { hover: "#outside" }
    ],
    read: emphasis,
    expected: []
  })),
  scatterPick(
    "hitAreaRadius",
    "grid",
    `series={[{id:"a",markerSize:4,data:Array.from({length:100},(_,i)=>({x:20+(i%10)*40,y:10+Math.floor(i/10)*22}))}]}`,
    [
      [80, 250],
      [102, 206],
      [469, 31],
      [244, 143]
    ],
    ["a:0", "a:20", "a:99", "a:54"]
  ),
  scatterPick(
    "hitAreaRadius",
    "ties",
    `series={[{id:"a",data:[{x:100,y:100}]},{id:"b",data:[{x:200,y:100}]}]}`,
    [
      [215, 155],
      [216, 155],
      [214, 155]
    ],
    ["a:0", "b:0", "a:0"]
  ),
  scatterPick(
    "hitAreaRadius",
    "grid-crossing",
    `series={[{id:"a",markerSize:5,data:Array.from({length:80},(_,i)=>({x:10+(i%10)*40,y:10+Math.floor(i/10)*22}))},{id:"b",markerSize:36,data:[{x:130,y:100}]}]}`,
    [
      [155, 155],
      [170, 155],
      [161, 120]
    ],
    ["a:42", "b:0", "a:62"]
  ),
  scatterPick(
    "disableHitArea",
    "overlap-direct",
    `disableHitArea series={[{id:"a",markerSize:30,data:[{x:100,y:100}]},{id:"b",markerSize:40,data:[{x:130,y:100}]}]}`,
    [
      [170, 155],
      [145, 155]
    ],
    ["b:0", "a:0"]
  ),
  scatterPick(
    "onItemClick",
    "default",
    pickSeries,
    [
      [45, 150],
      [125, 190],
      [305, 70],
      [490, 10]
    ],
    ["-", "a:0", "a:1", "a:1"]
  ),
  scatterPick(
    "hitAreaRadius",
    "numeric",
    `${pickSeries} hitAreaRadius={20}`,
    [
      [186, 155],
      [184, 155],
      [340, 55],
      [365, 70]
    ],
    ["-", "a:0", "a:0", "a:1"]
  ),
  scatterPick(
    "hitAreaRadius",
    "item",
    `${pickSeries} hitAreaRadius="item"`,
    [
      [176, 155],
      [171, 155],
      [356, 55],
      [361, 55]
    ],
    ["-", "a:0", "a:0", "a:1"]
  ),
  scatterPick(
    "hitAreaRadius",
    "narrow",
    `${pickSeries} hitAreaRadius={3}`,
    [
      [170, 155],
      [166, 155],
      [369, 55],
      [365, 55]
    ],
    ["-", "a:0", "a:0", "a:1"]
  ),
  scatterPick(
    "disableHitArea",
    "direct",
    `${pickSeries} disableHitArea hitAreaRadius={80}`,
    [
      [182, 155],
      [165, 155],
      [385, 55],
      [365, 55]
    ],
    ["-", "a:0", "a:0", "a:1"]
  ),
  ...["disableClosestPoint", "disableVoronoi"].map((prop) =>
    scatterPick(
      prop,
      prop,
      `${pickSeries} ${prop}`,
      [
        [115, 180],
        [310, 75]
      ],
      ["a:0", "a:1"]
    )
  ),
  scatterPick(
    "hitAreaRadius",
    "edge",
    `series={[{id:"a",markerSize:5,data:[{x:100,y:100}]},{id:"b",markerSize:40,data:[{x:200,y:100}]}]}`,
    [
      [205, 155],
      [190, 155],
      [234, 155]
    ],
    ["b:0", "a:0", "b:0"]
  ),
  scatterPick(
    "hitAreaRadius",
    "overlap",
    `hitAreaRadius="item" series={[{id:"a",markerSize:30,data:[{x:100,y:100}]},{id:"b",markerSize:50,data:[{x:130,y:100}]}]}`,
    [
      [170, 155],
      [190, 155],
      [150, 155]
    ],
    ["a:0", "b:0", "a:0"]
  ),
  scatterPick(
    "hitAreaRadius",
    "mapped",
    `hitAreaRadius="item" zAxis={[{sizeMap:{type:"continuous",min:0,max:10,size:[4,30]}}]} series={[{id:"a",data:[{x:100,y:100,sizeValue:0},{x:200,y:100,sizeValue:10}]}]}`,
    [
      [175, 155],
      [245, 155],
      [165, 155]
    ],
    ["-", "a:1", "a:0"]
  ),
  scatterPick(
    "onItemClick",
    "hidden",
    `hiddenItems={[{type:"scatter",seriesId:"skip"}]} series={[{id:"skip",data:[{x:100,y:100}]},{id:"keep",data:[{x:-1,y:100},{x:250,y:100}]}]}`,
    [
      [67, 155],
      [165, 155]
    ],
    ["keep:1", "keep:1"]
  ),
  scatterPick(
    "onItemClick",
    "dataset",
    `dataset={[{v:100,w:100},{v:300,w:200}]} series={[{id:3,datasetKeys:{x:"v",y:"w"}}]}`,
    [
      [160, 205],
      [342, 48]
    ],
    ["3:0", "3:1"]
  ),
  ...(["onHighlightChange", "onTooltipItemChange"] as const).flatMap((prop) => [
    scatterChanges(prop, "", "nearest"),
    scatterChanges(prop, `hitAreaRadius="item"`, "item"),
    scatterChanges(prop, "disableHitArea", "direct")
  ]),
  bars(
    "BarSeries.baseline",
    "axis-guide-log-min",
    `xAxis={[{id:"t",data:[1,2,3]}]} yAxis={[{min:1,max:100,scaleType:"log"}]} series={[{baseline:"min",data:[2,10,80]}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  bars(
    "BarSeries.baseline",
    "axis-guide-log-horizontal",
    `layout="horizontal" xAxis={[{scaleType:"log"}]} yAxis={[{id:"t",scaleType:"band",data:[1,2]}]} series={[{data:[1,100]}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  ...[
    [1, 100, 4],
    [0.1, 10, 6],
    [2, 8, 8],
    [1, 100000, 3]
  ].map(([min, max, ticks]) =>
    lines(
      "XAxis.scaleType",
      `axis-guide-log-${min}-${max}`,
      `xAxis={[{id:"t",scaleType:"log",data:[${min},${max}],min:${min},max:${max},tickNumber:${ticks}}]} grid={{vertical:true}} series={[{data:[1,3]}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
    )
  ),
  bars(
    "YAxis.scaleType",
    "axis-guide-log-bars",
    `xAxis={[{id:"t",data:[1,2,3]}]} yAxis={[{min:1,max:100,scaleType:"log"}]} series={[{data:[2,10,80]}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  ...(["BarChart", "LineChart"] as const).map((chart) => ({
    id: `x-charts-axis-guide-update-${chart}`,
    feature: `${chart}.highlightedAxis`,
    imports: ["useState"],
    materialImports: [chart],
    source: `function App(){const [row,setRow]=useState(0);return <div id="probe"><button id="change" onClick={()=>setRow(row+1)}>Next</button><${chart} ${size} xAxis={[{id:"t",scaleType:"band",data:["A","B","C"]}]} series={[{data:[2,4,3]}]} highlightedAxis={row===3?[]:[{axisId:"t",dataIndex:row}]}/></div>;}`,
    steps: ["#change", "#change", "#change"],
    read: drawing,
    expected: []
  })),
  lines(
    "LineChart.highlightedAxis",
    "axis-guide-secondary",
    `xAxis={[{id:"left",data:[0,1,2],scaleType:"linear"},{id:"right",data:[20,40,100],scaleType:"linear",position:"top"}]} series={[{data:[1,3,1]},{data:[2,1,2],xAxisId:"right"}]} highlightedAxis={[{axisId:"right",dataIndex:1},{axisId:"left",dataIndex:0}]}`
  ),
  lines(
    "LineChart.highlightedAxis",
    "axis-guide-default",
    `series={[{data:[1,3,1]}]} highlightedAxis={[{axisId:"DEFAULT_X_AXIS_KEY",dataIndex:1}]}`
  ),
  lines(
    "LineChart.highlightedAxis",
    "axis-guide-log",
    `xAxis={[{id:"t",scaleType:"log",data:[1,10,100],min:1,max:100}]} series={[{data:[1,3,1]},{data:[2,1,2],shape:"circle"}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  lines(
    "LineChart.axisHighlight",
    "axis-guide-one-point",
    `xAxis={[{id:"t",data:[1],scaleType:"point"}]} series={[{data:[4]}]} highlightedAxis={[{axisId:"t",dataIndex:0}]} axisHighlight={{x:"band"}}`
  ),
  ...[
    ["band", ""],
    ["line", `axisHighlight={{x:"line"}}`],
    ["off", `axisHighlight={{x:"none"}}`],
    ["reversed", `axisHighlight={{x:"band"}}`]
  ].map(([name, option]) =>
    bars(
      name === "band" ? "BarChart.highlightedAxis" : "BarChart.axisHighlight",
      `axis-guide-bars-${name}`,
      `xAxis={[{id:"time",data:["A","B","C","D"],categoryGapRatio:0.4,reverse:${name === "reversed"}}]} series={[{data:[2,5,3,1]}]} highlightedAxis={[{axisId:"time",dataIndex:0},{axisId:"time",dataIndex:2}]} ${option}`
    )
  ),
  ...["band", "line"].map((kind) =>
    bars(
      "BarChart.axisHighlight",
      `axis-guide-horizontal-${kind}`,
      `layout="horizontal" yAxis={[{id:7,data:["A","B","C"],reverse:true}]} series={[{data:[2,5,3]}]} highlightedAxis={[{axisId:7,dataIndex:2}]} axisHighlight={{y:"${kind}"}}`
    )
  ),
  bars(
    "BarChart.highlightedAxis",
    "axis-guide-bars-invalid",
    `xAxis={[{id:"time",data:["A","B","C"]}]} series={[{data:[3,4,1]}]} highlightedAxis={[{axisId:"other",dataIndex:1},{axisId:"time",dataIndex:30},{axisId:"time",dataIndex:2}]}`
  ),
  bars(
    "BarChart.axisHighlight",
    "axis-guide-both",
    `xAxis={[{id:"x",data:["A","B","C"]}]} yAxis={[{id:"y",data:[0,3,6],min:0,max:6}]} series={[{data:[3,4,1]}]} highlightedAxis={[{axisId:"y",dataIndex:1},{axisId:"x",dataIndex:2}]} axisHighlight={{y:"line"}}`
  ),
  ...[
    ["line", ""],
    ["band", `axisHighlight={{x:"band"}}`],
    ["off", `axisHighlight={{x:"none"}}`],
    ["disabled", "disableLineItemHighlight"],
    ["override", "disableLineItemHighlight"]
  ].map(([name, option]) =>
    lines(
      name === "line"
        ? "LineChart.highlightedAxis"
        : name === "disabled"
          ? "LineChart.disableLineItemHighlight"
          : name === "override"
            ? "LineSeries.disableHighlight"
            : "LineChart.axisHighlight",
      `axis-guide-lines-${name}`,
      `xAxis={[{id:"time",scaleType:"point",data:["A","B","C"]}]} series={[{data:[3,4,2],showMark:true},{data:[1,2,3],shape:"square",${name === "override" ? "disableHighlight:false" : ""}}]} highlightedAxis={[{axisId:"time",dataIndex:1}]} ${option}`
    )
  ),
  lines(
    "LineSeries.disableHighlight",
    "axis-guide-lines-one",
    `xAxis={[{id:"t",scaleType:"band",data:[1,2,3]}]} series={[{data:[2,3,1],disableHighlight:true},{data:[1,2,3],shape:"diamond",color:"red"}]} highlightedAxis={[{axisId:"t",dataIndex:2}]}`
  ),
  lines(
    "LineChart.highlightedAxis",
    "axis-guide-lines-multiple",
    `xAxis={[{id:"t",data:[1,2,3,4],reverse:true}]} series={[{data:[2,3,1,4],curve:"linear",colorGetter:({dataIndex})=>dataIndex===3?"red":"green"}]} highlightedAxis={[{axisId:"t",dataIndex:0},{axisId:"t",dataIndex:3}]}`
  ),
  lines(
    "LineChart.highlightedAxis",
    "axis-guide-lines-stack",
    `xAxis={[{id:"t",data:[1,2,3]}]} series={[{stack:"a",data:[2,3,1]},{stack:"a",data:[1,2,3],shape:"circle"},{data:[1,null,2]}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  lines(
    "LineChart.highlightedAxis",
    "axis-guide-lines-hidden",
    `xAxis={[{id:"t",data:[0,1,2]}]} yAxis={[{min:0,max:5}]} hiddenItems={[{type:"line",seriesId:"a"}]} series={[{id:"a",data:[2,3,1]},{data:[1,7,3]}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  lines(
    "LineChart.axisHighlight",
    "axis-guide-continuous",
    `xAxis={[{id:"t",scaleType:"linear",data:[1,4,8]}]} series={[{data:[2,3,1]}]} axisHighlight={{x:"band"}} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  lines(
    "LineChart.highlightedAxis",
    "axis-guide-long-domain",
    `xAxis={[{id:"t",scaleType:"linear",data:[-10,0,10,20,30,40]}]} series={[{data:[1,3,1],shape:"circle"},{data:[2,1,2],shape:"circle"}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  ...["start", "end"].map((mark) =>
    lines(
      "LineSeries.showMark",
      `axis-guide-endpoint-${mark}`,
      `series={[{showMark:"${mark}",data:[null,2,3,5,null]},{showMark:"${mark}",data:[null,null,null,null,null]}]}`
    )
  ),
  lines(
    "LineSeries.showMark",
    "axis-guide-endpoint-controlled",
    `xAxis={[{id:"t",data:[0,1,2]}]} series={[{showMark:"end",data:[2,3,1]},{showMark:"start",disableHighlight:true,data:[1,2,3]}]} highlightedAxis={[{axisId:"t",dataIndex:1}]}`
  ),
  ...["step", "stepBefore", "stepAfter"].flatMap((curve) =>
    [true, false].map((strict) =>
      lines(
        "LineSeries.strictStepCurve",
        `strict-steps-${curve}-${strict}`,
        `series={[{area:true,curve:"${curve}",strictStepCurve:${strict},data:[4,2,null,5,1]}]}`
      )
    )
  ),
  lines(
    "LineSeries.strictStepCurve",
    "strict-steps-band",
    `xAxis={[{scaleType:"band",data:["A","B","C"]}]} series={[{curve:"stepBefore",strictStepCurve:true,data:[2,4,3]}]}`
  ),
  bars(
    "BarChart.hiddenItems",
    "stack-visibility-ordered",
    `${names} hiddenItems={[{seriesId:"b"}]} series={[{id:"a",stack:"s",stackOrder:"ascending",data:[4,2,3]},{id:"b",stack:"s",data:[9,8,7]},{id:"c",stack:"s",data:[2,3,3]}]}`
  ),
  ...stackVisibilityCases(),
  bars(
    "BarChart.hiddenItems",
    "stack-visibility-horizontal",
    `layout="horizontal" hiddenItems={[{seriesId:"b"}]} xAxis={[{domainSeries:"visible"}]} series={[{id:"a",stack:"s",data:[4,-2,3]},{id:"b",stack:"s",data:[9,-8,7]},{id:"c",stack:"s",data:[2,-3,3]}]}`
  ),
  lines(
    "LineChart.hiddenItems",
    "stack-visibility-area",
    `${lineNames} hiddenItems={[{seriesId:"b"}]} series={[{id:"a",area:true,stack:"s",data:[4,2,3]},{id:"b",area:true,stack:"s",data:[9,8,7]},{id:"c",area:true,stack:"s",data:[2,3,3]}]}`
  ),
  lines(
    "LineSeries",
    "stack-visibility-unequal",
    `${lineNames} series={[{data:[2,4,6]},{data:[1,2]},{data:[5],showMark:true}]}`
  ),
  bars(
    "BarSeries",
    "stack-visibility-unequal-bars",
    `${names} series={[{data:[2,4,6]},{data:[1,2]},{data:[5]}]}`
  ),
  ...(
    [
      ["Scatter", scatters, scatterSet],
      ["Radar", radars, radarSet]
    ] as const
  ).flatMap(([name, make, props]) => [
    make(
      `${name}Chart.hiddenItems`,
      `visibility-${name}-hidden`,
      `${props} hiddenItems={[{seriesId:"b"}]}`
    ),
    make(
      `${name}Chart.initialHiddenItems`,
      `visibility-${name}-initial`,
      `${props} initialHiddenItems={[{type:"${name.toLowerCase()}",seriesId:"a"}]}`
    ),
    make(
      `${name}Chart.series`,
      `visibility-${name}-both`,
      `${props} hiddenItems={[]} initialHiddenItems={[{seriesId:"b"}]}`
    ),
    make(
      `${name}Series`,
      `visibility-${name}-all-hidden-requested`,
      `${props} hiddenItems={[{seriesId:"a"},{seriesId:"b"}]}`
    ),
    visibilityClick(`${name}Chart`, props, `${name}Chart.onHiddenItemsChange`, true),
    visibilityClick(
      `${name}Chart`,
      props,
      "ChartsLegend.toggleVisibilityOnClick",
      false
    )
  ]),
  visibilityClick("PieChart", pieSet, "PieChart.onHiddenItemsChange", false),
  visibilityClick("PieChart", pieSet, "PieChart.onHiddenItemsChange", true),
  visibilityClick(
    "RadarChart",
    radarSet + ' initialHiddenItems={[{seriesId:"a"}]} hiddenItems={[{seriesId:"b"}]}',
    "RadarChart.hiddenItems",
    false
  ),
  ...(["X", "Y"] as const).map((axis) =>
    scatters(
      `${axis}Axis.domainSeries`,
      `visibility-domain-${axis}`,
      `${scatterSet} hiddenItems={[{seriesId:"b"}]} ${axis.toLowerCase()}Axis={[{domainSeries:"visible"}]}`
    )
  ),
  scatters(
    "ScatterChart.margin",
    "visibility-margin",
    `${scatterSet} margin={{left:44,top:30,right:27,bottom:16}} hiddenItems={[{seriesId:"b"}]} xAxis={[{domainSeries:"visible"}]} yAxis={[{domainSeries:"visible"}]}`
  ),
  ...(["hiddenItems", "initialHiddenItems"] as const).map((prop): Probe => ({
    id: `x-charts-pie-order-update-${prop}`,
    feature: `PieChart.${prop}`,
    imports: ["useState"],
    materialImports: ["PieChart"],
    source: `function App(){const [row,setRow]=useState(0); return <div id="probe"><button id="change" onClick={()=>setRow(1)}>Change</button><PieChart ${size} ${prop}={[{seriesId:"p",dataIndex:row}]} series={[{${orderedPie},arcLabel:"value"}]}/></div>;}`,
    steps: ["#change"],
    read: pieVisibility,
    expected: [
      "3/0 1/1 3/1 2/1",
      prop === "hiddenItems" ? "3/1 1/0 3/1 2/1" : "3/0 1/1 3/1 2/1"
    ]
  })),
  pies(
    "PieChart.hiddenItems",
    "pie-order-legend",
    `hiddenItems={[{seriesId:"p",dataIndex:1}]} series={[{id:"p",sortingValues:"asc",data:[{label:"A",value:4},{label:"B",value:1},{label:"C",value:3}]}]}`,
    {
      read: (node) =>
        [...node.querySelectorAll("li")]
          .map((el) =>
            [
              el.textContent,
              el.getAttribute("data-index"),
              el.firstElementChild?.classList.contains("MuiChartsLegend-hidden")
            ].join("/")
          )
          .join(" "),
      expected: ["A/0/false B/1/true C/2/false"]
    }
  ),
  ...["asc", "desc", "none"].map((order) =>
    pies(
      "PieSeries.sortingValues",
      `pie-order-${order}`,
      `series={[{${orderedPie},sortingValues:"${order}",arcLabel: item => item.index+"/"+item.dataIndex}]}`
    )
  ),
  pies(
    "PieSeries.sortingValues",
    "pie-order-custom",
    `series={[{${orderedPie},sortingValues:(a,b)=>Math.abs(a-2)-Math.abs(b-2),startAngle:25,endAngle:312,arcLabel:"formattedValue",valueFormatter:(item,context)=>item.index+"/"+context.dataIndex}]}`
  ),
  pies(
    "PieSeries",
    "pie-order-many",
    `series={[{sortingValues:"desc",arcLabel: item=>item.id+"/"+item.index,data:[${Array.from({ length: 21 }, (_, i) => `{id:${i},value:${1 + ((i * 7) % 5)}}`).join(",")}]}]}`
  ),
  pies(
    "PieChart.hiddenItems",
    "pie-order-hidden",
    `hiddenItems={[{seriesId:"p",dataIndex:1},{type:"pie",seriesId:"p",dataIndex:3}]} series={[{${orderedPie},sortingValues:"asc",arcLabel:item=>item.index+"/"+item.hidden}]}`
  ),
  pies(
    "PieChart.initialHiddenItems",
    "pie-order-initial",
    `initialHiddenItems={[{seriesId:"p",dataIndex:0}]} series={[{${orderedPie},arcLabel:"value"}]}`
  ),
  pies(
    "PieChart.hiddenItems",
    "pie-order-visible-labels",
    `initialHiddenItems={[{seriesId:"p",dataIndex:0}]} hiddenItems={[{seriesId:"p",dataIndex:2}]} series={[{${orderedPie},arcLabel:"value"}]}`,
    { read: pieVisibility }
  ),
  pies(
    "PieChart.hiddenItems",
    "pie-order-all-hidden",
    `hiddenItems={[{seriesId:"p",dataIndex:0},{seriesId:"p",dataIndex:1}]} series={[{id:"p",data:[{value:1},{value:2}],arcLabel:"value"}]}`
  ),
  pointClick(
    "PieChart",
    `hiddenItems={[{seriesId:"p",dataIndex:2}]} series={[{${orderedPie},sortingValues:"asc",valueFormatter:(item,ctx)=>item.index+"/"+ctx.dataIndex}]}`,
    [
      [280, 100],
      [300, 180],
      [190, 150]
    ],
    ["pie:p:1:b:1:1:0/1:blue", "pie:p:3:d:3:2:1/3:orange", "pie:p:0:a:0:3:2/0:red"],
    "pie-order-index"
  ),
  pointClick(
    "PieChart",
    `highlightedItem={{seriesId:"p",dataIndex:0}} series={[{id:"p",outerRadius:75,highlightScope:{highlight:"item",fade:"global"},highlighted:{additionalRadius:25,color:"red"},faded:{outerRadius:45},data:[{id:"a",value:1,color:"blue"},{id:"b",value:1,color:"green"}]}]}`,
    [
      [340, 150],
      [190, 150],
      [215, 150]
    ],
    ["pie:p:0:a:0:1:1:red", "pie:p:0:a:0:1:1:red", "pie:p:1:b:1:1:1:green"],
    "emphasis-pie-click"
  ),
  ...emphasisCases(),
  radars(
    "RadarChart.highlight",
    "emphasis-radar-series",
    `highlight="series" highlightedItem={{seriesId:"b"}} radar={{metrics:["A","B","C"],max:6}} series={[{id:"a",data:[2,3,4]},{id:"b",data:[3,2,4]}]}`,
    { read: emphasis }
  ),
  ...[
    ["solid", "cornerRadius:8"],
    ["ring", "cornerRadius:9,innerRadius:42"],
    ["partial", "cornerRadius:7,innerRadius:25,startAngle:-45,endAngle:195"],
    ["reverse", "cornerRadius:7,innerRadius:25,startAngle:235,endAngle:-15"],
    ["narrow", "cornerRadius:32,innerRadius:40,outerRadius:95,endAngle:50"],
    ["thickness", "cornerRadius:120,innerRadius:78,outerRadius:90"],
    ["padded", "cornerRadius:6,innerRadius:30,paddingAngle:4"],
    ["plain-gap", "innerRadius:35,paddingAngle:6"],
    ["collapsed", "cornerRadius:8,innerRadius:12,paddingAngle:8,endAngle:98"],
    ["half", "cornerRadius:5,innerRadius:40,endAngle:180,sortingValues:'asc'"]
  ].map(([name, options]) =>
    pies(
      name === "plain-gap" ? "PieSeries.paddingAngle" : "PieSeries.cornerRadius",
      `pie-corners-${name}`,
      `series={[{${options},arcLabel:"value",data:[{value:2},{value:7},{value:1},{value:0}]}]}`
    )
  ),
  pies(
    "PieSeries.cornerRadius",
    "pie-corners-whole",
    `series={[{cornerRadius:12,innerRadius:50,data:[{value:2}]}]}`
  ),
  pies(
    "PieSeries.cornerRadius",
    "pie-corners-override",
    `highlightedItem={{seriesId:"a",dataIndex:1}} series={[{id:"a",cornerRadius:2,innerRadius:32,highlightScope:{highlight:"item",fade:"global"},highlighted:{cornerRadius:14,paddingAngle:4},faded:{cornerRadius:5},data:[{value:3},{value:2},{value:7}]}]}`
  ),
  pies(
    "PieSeries.colorGetter",
    "pie-corners-colors",
    `colors={["red","blue"]} series={[{colorGetter:()=>"green",color:"orange",data:[{value:1},{value:3,color:"purple"},{value:4}]}]}`
  ),
  pies(
    "PieChart.dataset",
    "pie-corners-dataset",
    `dataset={[{value:98},{value:99}]} series={[{cornerRadius:6,arcLabel:"value",data:[{value:1},{value:3},{value:4}]}]}`
  ),
  pies(
    "PieSeries.cornerRadius",
    "pie-corners-semicircles",
    `series={[{cornerRadius:30,innerRadius:45,outerRadius:135,paddingAngle:6,data:[{value:1},{value:1}]}]}`
  ),
  pointClick(
    "PieChart",
    `series={[{id:"r",cornerRadius:30,innerRadius:45,outerRadius:135,paddingAngle:6,data:[{id:"a",value:1,color:"red"},{id:"b",value:1,color:"blue"}]}]}`,
    [
      [262, 22],
      [255, 90],
      [340, 150],
      [240, 105],
      [235, 105],
      [160, 150]
    ],
    [
      "ready",
      "ready",
      "pie:r:0:a:0:1:1:red",
      "pie:r:1:b:1:1:1:blue",
      "pie:r:1:b:1:1:1:blue",
      "pie:r:1:b:1:1:1:blue"
    ],
    "pie-corners-ring"
  ),
  pointClick(
    "PieChart",
    `series={[{id:"r",cornerRadius:10,startAngle:90,endAngle:-90,data:[{id:"a",value:1,color:"red"},{id:"b",value:1,color:"blue"}]}]}`,
    [
      [250, 240],
      [310, 90],
      [190, 90]
    ],
    ["ready", "pie:r:0:a:0:1:1:red", "pie:r:1:b:1:1:1:blue"],
    "pie-corners-reverse"
  ),
  pies(
    "PieSeries.highlighted",
    "emphasis-pie-expand",
    `highlightedItem={{seriesId:"a",dataIndex:1}} series={[{id:"a",innerRadius:20,outerRadius:80,arcLabel:"value",highlightScope:{highlight:"item",fade:"global"},highlighted:{additionalRadius:12,innerRadius:25,arcLabelRadius:62,color:"#123456"},data:[{value:2},{value:3},{value:5}]}]}`
  ),
  pies(
    "PieSeries.faded",
    "emphasis-pie-shrink",
    `highlightedItem={{seriesId:"a",dataIndex:0}} series={[{id:"a",innerRadius:10,outerRadius:90,arcLabel:"value",highlightScope:{highlight:"item",fade:"series"},faded:{outerRadius:58,arcLabelRadius:32,color:"#654321"},data:[{value:2},{value:3},{value:5}]}]}`
  ),
  ...(["X", "Y"] as const).flatMap((direction) => [
    axisPart(
      direction,
      "className",
      "name",
      "",
      `className:"test-axis test-secondary"`
    ),
    axisPart(
      direction,
      "classes",
      "classes",
      "",
      `classes:{root:"test-root",direction${direction}:"test-direction",${direction === "X" ? "bottom" : "left"}:"test-side",line:"test-line",tick:"test-tick",tickLabel:"test-value",tickContainer:"test-group",label:"test-title"}`
    ),
    axisPart(
      direction,
      "offset",
      "offset",
      `offset={11} position="${direction === "X" ? "top" : "right"}"`
    ),
    axisPart(direction, "offset", "inward", `offset={-7}`),
    axisPart(
      direction,
      "slotProps",
      "options",
      `slotProps={{axisLine:{"data-part":"rule"},axisTick:{"data-part":"tick",${direction === "X" ? "y2" : "x2"}:13},axisLabel:{className:"test-title", "data-part":"label"},axisTickLabel:{className:"test-number","data-part":"value"}}}`
    ),
    axisPart(
      direction,
      "slots",
      "custom",
      `slots={{axisLine:p=><line className="test-custom-line" x1={p.x1} x2={p.x2} y1={p.y1} y2={p.y2}/>,axisTick:p=><circle className="test-custom-tick" cx={p.x2} cy={p.y2} r={2}/>,axisTickLabel:p=><text className="test-custom-value" x={p.x} y={p.y}>{p.text+"!"}</text>,axisLabel:p=><text className="test-custom-title" x={p.x} y={p.y}>{p.text+"?"}</text>}}`
    )
  ]),

  bars(
    "XAxis.slotProps",
    "axis-part-chart-options",
    `${axis('className:"test-category",label:"Year"')} yAxis={[{id:"sales",tickInterval:[0,2,4,6],classes:{tick:"test-amount"}}]} slotProps={{axisTick:{"data-part":"both"},axisLine:{className:"test-edge"}}}`,
    { read: axisParts }
  ),
  lines(
    "YAxis.slots",
    "axis-part-chart-custom",
    `${lineValues('id:"sales",tickInterval:[0,2,4,6]')} slots={{axisTick:p=><circle className="test-dot" cx={p.x2} cy={p.y2} r={3}/>}}`,
    { read: axisParts }
  ),
  ...allCharts.flatMap(([name, make, props]) => [
    make(
      `${name}Chart.slots`,
      `slots-${name.toLowerCase()}`,
      `${props} ${customSlots}`,
      { read: slotOrder }
    ),
    make(
      `${name}Chart.showToolbar`,
      `slots-show-${name.toLowerCase()}`,
      `${props} showToolbar ${customSlots}`,
      { read: slotOrder }
    ),
    make(
      `${name}Chart.hideLegend`,
      `slots-hide-${name.toLowerCase()}`,
      `${props} showToolbar hideLegend ${customSlots}`,
      { read: slotOrder }
    )
  ]),

  ...allCharts.map(([name, make, props]) =>
    make(
      `${name}Chart.slotProps`,
      `legend-slot-${name.toLowerCase()}`,
      `${name === "Pie" ? slices : props.replace("data:", 'id:"a",label:"North",data:')} slotProps={{legend:{direction:"${name === "Pie" || name === "Scatter" ? "horizontal" : "vertical"}",className:"custom-list",tabIndex:2,classes:{item:"custom-row",label:"custom-name"}}}}`,
      { read: legendOptions }
    )
  ),
  bars(
    "ChartsLegend.direction",
    "legend-direction",
    `${labelled} slotProps={{legend:{direction:"vertical"}}}`,
    { read: legendOptions }
  ),
  lines(
    "ChartsLegend.className",
    "legend-class-name",
    `${labelled} slotProps={{legend:{className:"custom-first custom-second"}}}`,
    { read: legendOptions }
  ),
  pies(
    "ChartsLegend.classes",
    "legend-classes",
    `${slices} slotProps={{legend:{classes:{root:"custom-root",vertical:"custom-stack",item:"custom-entry",series:"custom-series",mark:"custom-marker",label:"custom-label"}}}}`,
    { read: legendOptions }
  ),
  bars(
    "ChartsLegend.tabIndex",
    "legend-tab-index",
    `${labelled} slotProps={{legend:{tabIndex:-1}}}`,
    { read: legendOptions }
  ),
  ...[
    ["BarChart", labelled],
    ["PieChart", slices]
  ].map(([chart, series]) => ({
    id: `x-charts-legend-click-${chart.toLowerCase()}`,
    feature: "ChartsLegend.onItemClick",
    materialImports: [chart],
    imports: ["useState"],
    source: `function App() { const [message,setMessage]=useState("ready"); return <div id="probe"><span id="message">{message}</span><${chart} ${size} ${series} slotProps={{legend:{onItemClick:(event,item,index)=>setMessage(item.type+":"+item.seriesId+":"+item.label+":"+item.color+":"+item.dataIndex+":"+index)}}} /></div>; }`,
    steps: ["#probe li:last-child button", "#probe li:first-child button"],
    read: (node: HTMLElement) => node.querySelector("#message")!.textContent!,
    expected: []
  })),

  lines(
    "YAxis.colorMap",
    "gradient-line",
    `id="plot" yAxis={[{id:"heat level",min:0,max:10,colorMap:{type:"continuous",min:0,max:10,color:["#135","#eca"]}}]} series={[{area:true,showMark:true,data:[0,5,10]}]}`,
    { read: gradients }
  ),
  lines(
    "XAxis.colorMap",
    "gradient-reverse",
    `id="trend" xAxis={[{id:"age",scaleType:"linear",reverse:true,min:0,max:10,data:[0,5,10],colorMap:{type:"continuous",min:2,max:8,color:t=>t<0.5?"red":"blue"}}]} series={[{data:[2,5,1]}]}`,
    { read: gradients }
  ),
  lines(
    "YAxis.colorMap",
    "gradient-cuts",
    `id="steps" yAxis={[{id:"price",reverse:true,min:0,max:10,colorMap:{type:"piecewise",thresholds:[0,5,10],colors:["red","pink","green","blue"]}}]} series={[{area:true,data:[0,5,10]}]}`,
    { read: gradients }
  ),
  lines(
    "LineSeries.area",
    "gradient-priority",
    `xAxis={[{id:"x",scaleType:"linear",min:0,max:10,data:[0,5,10],colorMap:{type:"piecewise",thresholds:[5],colors:["red","blue"]}}]} yAxis={[{id:"y",min:1,max:100,scaleType:"log",colorMap:{type:"continuous",min:1,max:100,color:["#000","#fff"]}}]} series={[{area:true,data:[1,10,100]}]}`,
    { read: gradients }
  ),
  scatters(
    "ScatterChart.zAxis",
    "gradient-z",
    `zAxis={[{id:"volume",colorMap:{type:"continuous",min:5,max:10,color:["#123","#abc"]}}]} series={[{data:[{x:1,y:3,z:5},{x:4,y:5,z:10}]}]}`,
    { read: gradients }
  ),
  ...allCharts.map(([name, probe, data]) =>
    probe(`${name}Chart.id`, `ramp-id-${name}`, `id="chart-${name}" ${data}`, {
      read: (node) =>
        node.querySelector(".MuiChartsSvgLayer-root")!.getAttribute("id") ?? "absent"
    })
  ),
  bars(
    "YAxis.colorMap",
    "ramp-bar",
    `id="sales" yAxis={[{id:"net",min:-5,max:15,colorMap:{type:"continuous",min:0,max:10,color:["red","blue"]}}]} series={[{data:[-5,1,5,10,15]}]}`
  ),
  scatters(
    "ScatterChart.zAxis",
    "ramp-bubbles",
    `id="bubbles" zAxis={[{id:"z",colorMap:{type:"continuous",min:0,max:10,color:["#000000","#ffffff"],unknownColor:"gray"},sizeMap:{type:"continuous",min:0,max:16,size:[2,10]}}]} series={[{data:[{x:1,y:3,z:0,sizeValue:-1},{x:2,y:4,z:5,sizeValue:4},{x:3,y:2,z:10,sizeValue:25},{x:4,y:1}]}]}`
  ),
  scatters(
    "ScatterSeries.sizeAxisId",
    "ramp-log",
    `zAxis={[{id:"base"},{id:"sizes",min:1,max:100,sizeMap:{type:"continuous",size:[2,12],interpolator:"log"}}]} series={[{sizeAxisId:"sizes",data:[{x:1,y:3,sizeValue:1},{x:2,y:2,sizeValue:10},{x:3,y:1,sizeValue:100}]}]}`
  ),
  scatters(
    "ScatterSeries.colorAxisId",
    "ramp-flat",
    `zAxis={[{id:"color",min:4,max:4,colorMap:{type:"continuous",color:["rgb(10, 20, 30)","#fa0"]},sizeMap:{type:"continuous",size:t=>t*10+1}}]} series={[{colorAxisId:"color",data:[{x:1,y:2,colorValue:-1,sizeValue:4},{x:2,y:3,colorValue:7,sizeValue:0}]}]}`
  ),
  bars(
    "YAxis.colorMap",
    "ramp-alpha",
    `yAxis={[{colorMap:{type:"continuous",min:10,max:0,color:["transparent","#557799"]}}]} series={[{data:[-1,2,5,10,11]}]}`
  ),
  scatters(
    "ScatterSeries.sizeAxisId",
    "ramp-linear",
    `zAxis={[{id:"size",data:[-2,5,14],sizeMap:{type:"continuous",min:0,max:10,size:[2,12],interpolator:"linear"}}]} series={[{sizeAxisId:"size",data:[{x:1,y:1},{x:2,y:2},{x:3,y:3}]}]}`
  ),
  bars(
    "XAxis.colorMap",
    "ramp-callback",
    `layout="horizontal" xAxis={[{colorMap:{type:"continuous",min:1,max:5,color:(t)=>t<0?"red":t>=1?"blue":"teal"}}]} series={[{data:[-1,1,3,5,8]}]}`
  ),
  bars(
    "XAxis.colorMap",
    "maps-category",
    `xAxis={[{scaleType:"band",data:["west","east","north"],colorMap:{type:"ordinal",colors:["#140055","#214466"]}}]} series={[{data:[2,4,7]}]}`
  ),
  bars(
    "YAxis.colorMap",
    "maps-threshold",
    `xAxis={[{scaleType:"band",data:["a","b","c"],colorMap:{type:"ordinal",colors:["red"]}}]} yAxis={[{colorMap:{type:"piecewise",thresholds:[2,5],colors:["pink","teal","navy"]}}]} series={[{data:[1,2,5],colorGetter:()=>"yellow"}]}`
  ),
  bars(
    "YAxis.colorMap",
    "maps-horizontal",
    `layout="horizontal" yAxis={[{scaleType:"band",data:["a","b","c"],colorMap:{type:"ordinal",values:["b","a"],colors:["red","blue"],unknownColor:"gray"}}]} series={[{data:[2,5,4]}]}`
  ),
  scatters(
    "XAxis.colorMap",
    "maps-coordinate",
    `xAxis={[{colorMap:{type:"piecewise",thresholds:[4],colors:["red","blue"]}}]} series={[{data:[{x:1,y:3},{x:4,y:2},{x:6,y:7}],colorGetter:()=>"green"}]}`
  ),
  lines(
    "XAxis.colorMap",
    "maps-marks",
    `xAxis={[{scaleType:"point",data:["a","b","c"],colorMap:{type:"ordinal",values:["a","c"],colors:["red","blue"]}}]} series={[{showMark:true,data:[2,3,4],colorGetter:()=>"green"}]}`,
    {
      read: (node) =>
        [...node.querySelectorAll(".MuiLineChart-mark")]
          .map((mark) => mark.getAttribute("stroke"))
          .join(",")
    }
  ),
  scatters(
    "ScatterSeries.colorAxisId",
    "maps-color-id",
    `dataset={[{grade:2},{grade:5}]} zAxis={[{id:"first",colorMap:{type:"ordinal",colors:["red"]}},{id:"grade",dataKey:"grade",colorMap:{type:"piecewise",thresholds:[5],colors:["purple","pink"]}}]} series={[{colorAxisId:"grade",zAxisId:"first",data:[{x:1,y:3,z:0},{x:4,y:5,z:0}]}]}`
  ),
  scatters(
    "ScatterSeries.sizeAxisId",
    "maps-size-id",
    `zAxis={[{id:"small",sizeMap:{type:"ordinal",sizes:[2]}},{id:"volume",data:[2],sizeMap:{type:"piecewise",thresholds:[5],sizes:[3,9]}}]} series={[{sizeAxisId:"volume",markerSize:6,data:[{x:1,y:3,sizeValue:8},{x:4,y:5,sizeValue:5},{x:6,y:2}]}]}`
  ),
  scatters(
    "ScatterSeries.zAxisId",
    "maps-z-id",
    `zAxis={[{id:1,sizeMap:{type:"ordinal",values:[4,7],sizes:[5,9]}},{id:2,colorMap:{type:"ordinal",values:[1,3],colors:["tomato","navy"]}}]} series={[{zAxisId:2,data:[{x:1,y:3,z:1,colorValue:3,sizeValue:4},{x:4,y:5,z:1,sizeValue:7}]}]}`
  ),
  scatters(
    "ScatterChart.dataset",
    "rows-mixed",
    `dataset={[{u:2,v:7},{u:6,v:3}]} series={[{data:[{x:1,y:2},{x:4,y:6}]},{datasetKeys:{x:"u",y:"v"}}]}`
  ),
  scatters(
    "ScatterSeries.datasetKeys",
    "rows-keys",
    `dataset={[{a:1,b:6,key:"low"},{a:2,b:8,key:"high"}]} series={[{datasetKeys:{x:"b",y:"a",id:"key"},colorGetter:(item)=>item.value.id==="high"?"#134567":"#ba1234"}]}`
  ),
  scatters(
    "ScatterSeries.valueGetter",
    "rows-transform",
    `dataset={[{a:1,b:6},{a:2,b:8},{a:5,b:2}]} series={[{valueGetter:(row)=>({x:row.a*3,y:row.b-5})}]}`
  ),
  scatters(
    "ScatterSeries.valueGetter",
    "rows-priority",
    `dataset={[{a:1,b:6},{a:2,b:8},{a:5,b:2}]} series={[{datasetKeys:{x:"a",y:"b"},valueGetter:(row)=>({x:row.b,y:row.a})}]}`
  ),
  scatters(
    "ScatterSeries.colorGetter",
    "rows-color",
    `series={[{data:[{x:1,y:3},{x:3,y:3},{x:2,y:7}],colorGetter:(item)=>item.dataIndex===0?"#123456":item.value.y>4?"#00bb00":"#332211"}]}`
  ),
  bars(
    "BarSeries.colorGetter",
    "rows-bars-color",
    `series={[{data:[2,null,-4,6],colorGetter:(item)=>item.dataIndex===3?"#123456":(item.value ?? 0)<0?"#cd1234":"#12cd34"}]}`
  ),
  lines(
    "LineSeries.colorGetter",
    "rows-line-color",
    `series={[{data:[2,null,-4,6],colorGetter:(item)=>item.dataIndex===3?"#123456":(item.value ?? 0)<0?"#cd1234":"#12cd34"}]}`
  ),
  radars(
    "RadarSeries.colorGetter",
    "rows-radar-color",
    `radar={{metrics:["A","B","C"]}} series={[{data:[2,4,6],colorGetter:(item)=>item.dataIndex===2?"#123456":item.value===4?"#cd1234":"#12cd34"}]}`
  ),
  scatters(
    "ScatterChart.yAxis",
    "rows-y-domain",
    `yAxis={[{min:-5,max:15,reverse:true}]} series={[{data:[{x:1,y:2},{x:4,y:6}]}]}`
  ),
  scatters(
    "ScatterSeries.xAxisId",
    "rows-x-id",
    `xAxis={[{id:"first",min:0,max:10},{id:"other",min:0,max:100,position:"top"}]} series={[{data:[{x:1,y:2},{x:4,y:6}]},{xAxisId:"other",data:[{x:30,y:4},{x:70,y:5}]}]}`
  ),
  scatters(
    "ScatterSeries.yAxisId",
    "rows-y-id",
    `yAxis={[{id:"first",min:0,max:10},{id:"other",min:0,max:100,position:"right"}]} series={[{data:[{x:1,y:2},{x:4,y:6}]},{yAxisId:"other",data:[{x:2,y:40},{x:3,y:75}]}]}`
  ),
  bars(
    "BarChart.axesGap",
    "rows-bars-gap",
    `axesGap={14} yAxis={[{id:"a",position:"left"},{id:"b",position:"left"}]} series={[{data:[1,3,5]},{data:[10,15,30],yAxisId:"b"}]}`
  ),
  lines(
    "LineChart.axesGap",
    "rows-lines-gap",
    `axesGap={12} xAxis={[{id:"a",data:[0,1,2],position:"bottom"},{id:"b",data:[0,2,4],position:"bottom"}]} series={[{data:[1,3,5]},{data:[4,2,3],xAxisId:"b"}]}`
  ),
  scatters(
    "ScatterChart.axesGap",
    "rows-scatter-gap",
    `axesGap={11} yAxis={[{id:"a",position:"right"},{id:"b",position:"right"}]} series={[{data:[{x:1,y:2},{x:4,y:6}]},{yAxisId:"b",data:[{x:2,y:40},{x:3,y:75}]}]}`
  ),
  ...allCharts.flatMap(([name, probe, data]) => [
    probe(
      `${name}Chart.localeText`,
      `${name}-custom-loading`,
      `loading localeText={{loading:"Preparing chart"}} ${data}`
    ),
    probe(
      `${name}Chart.localeText`,
      `${name}-custom-empty`,
      `localeText={{noData:"No observations"}} ${name === "Radar" ? 'radar={{metrics:["A","B"]}}' : ""} series={[]}`
    ),
    ...(["Scatter", "Radar", "Pie"].includes(name)
      ? [probe(`${name}Chart.loading`, `${name}-loading`, `loading ${data}`)]
      : [])
  ]),
  pies(
    "PieSeries.arcLabelMinAngle",
    "pie-angle-filter",
    `series={[{arcLabel:"value", arcLabelMinAngle:90,data:[{value:1},{value:2},{value:5}]}]}`
  ),
  pies(
    "PieSeries.cy",
    "pie-center-y",
    `series={[{cy:"40%",outerRadius:80,data:[{value:1},{value:2}]}]}`,
    {
      read: (node) =>
        node.querySelector(".MuiPieChart-series")!.getAttribute("transform")!
    }
  ),
  pies(
    "PieChart.series",
    "pie-two-rings",
    `series={[{innerRadius:30,outerRadius:70,data:[{value:1},{value:3}]},{innerRadius:80,outerRadius:110,data:[{value:2},{value:1}]}]}`
  ),
  pies(
    "PieSeries.type",
    "pie-type",
    `series={[{type:"pie",data:[{value:2},{value:3}]}]}`
  ),
  lines(
    "LineSeries.dataKey",
    "line-key-gap",
    `dataset={[{v:1},{v:null},{v:4}]} series={[{dataKey:"v"}]}`
  ),
  lines(
    "LineSeries.label",
    "line-legend-function",
    `series={[{label:(place)=>"Line "+place,data:[4,5]}]}`,
    { read: legend }
  ),
  lines(
    "LineSeries.id",
    "line-series-id",
    `series={[{id:"sales",label:"Sales",data:[4,5]}]}`,
    { read: legend }
  ),
  scatters(
    "ScatterSeries.type",
    "scatter-type",
    `series={[{type:"scatter",data:[{x:2,y:3},{x:5,y:7}]}]}`
  ),
  scatters(
    "ScatterSeries.id",
    "scatter-id",
    `series={[{id:"visits",label:"Visits",data:[{x:2,y:3}]}]}`,
    { read: legend }
  ),
  scatters(
    "ScatterSeries.label",
    "scatter-legend-function",
    `series={[{label:(place)=>"Dots "+place,data:[{x:2,y:3}]}]}`,
    { read: legend }
  ),

  ...chartProbes.flatMap(([name, probe, data]) => [
    probe(`${name}Chart.desc`, `${name}-description`, `desc="Monthly totals" ${data}`, {
      read: (node) => {
        const surface = node.querySelector(".MuiChartsLayerContainer-root")!;
        return document.getElementById(surface.getAttribute("aria-describedby")!)!
          .textContent!;
      }
    }),
    probe(`${name}Chart.height`, `${name}-tall`, `width={310} height={525} ${data}`),
    ...(name === "Radar"
      ? []
      : [
          probe(
            `${name}Chart.width`,
            `${name}-wide`,
            `width={643} height={245} ${data}`
          ),
          probe(
            `${name}Chart.className`,
            `${name}-wrapper`,
            `className="monthly" ${data}`,
            {
              read: (node) =>
                String(!!node.querySelector(".monthly .MuiChartsLayerContainer-root"))
            }
          )
        ])
  ]),
  bars(
    "BarSeries.labelMarkType",
    "bar-legend-marks",
    `series={[{data:[1],label:"A",labelMarkType:"circle"},{data:[2],label:"B",labelMarkType:"line"},{data:[3],label:"C",labelMarkType:"line+mark"}]}`,
    { read: legendMarks }
  ),
  lines(
    "LineSeries.labelMarkType",
    "line-legend-marks",
    `series={[{data:[1],label:"A",labelMarkType:"square"},{data:[2],label:"B",labelMarkType:"circle"}]}`,
    { read: legendMarks }
  ),
  scatters(
    "ScatterSeries.labelMarkType",
    "scatter-legend-marks",
    `series={[{data:[{x:1,y:2}],label:"A",labelMarkType:"line"}]}`,
    { read: legendMarks }
  ),
  radars(
    "RadarSeries.labelMarkType",
    "radar-legend-marks",
    `radar={{metrics:["A","B"]}} series={[{data:[1,2],label:"A",labelMarkType:"circle"}]}`,
    { read: legendMarks }
  ),
  pies(
    "PieSeries.labelMarkType",
    "pie-legend-marks",
    `series={[{labelMarkType:"line",data:[{value:1,label:"A"},{value:2,label:"B",labelMarkType:"line"},{value:3,label:"C",labelMarkType:"square"}]}]}`,
    { read: legendMarks }
  ),
  bars(
    "BarSeries.stackOrder",
    "stable-large-stack",
    `series={[${Array.from({ length: 33 }, (_, i) => `{data:[${((i * 5) % 7) + 1}],stack:"a",stackOrder:"ascending"}`).join(",")}]}`
  ),

  ...allCharts.map(([name, probe, data]) => {
    const test = probe(`${name}Chart.children`, `${name}-children`, data, {
      read: (node) =>
        [...node.querySelectorAll(".MuiChartsSvgLayer-root > .annotation")]
          .map((shape) =>
            [shape.localName, shape.getAttribute("fill"), shape.getAttribute("r")].join(
              " "
            )
          )
          .join(",")
    });
    return {
      ...test,
      source: test.source.replace(
        "/></div>",
        `><circle className="annotation" fill="red" r={7} /><circle className="annotation" fill="blue" r={3} /></${name}Chart></div>`
      )
    };
  }),
  ...[
    [
      "signed",
      `borderRadius={15} series={[{data:[6,-5,0,0.6]}]} yAxis={[{min:-8,max:8}]}`
    ],
    ["horizontal", `layout="horizontal" borderRadius={12} series={[{data:[2,-4,6]}]}`],
    [
      "stack",
      `borderRadius={18} series={[{data:[4,-3,2],stack:"s"},{data:[0.3,-2,-4],stack:"s"}]} yAxis={[{min:-6,max:6}]}`
    ],
    [
      "reverse",
      `borderRadius={12} series={[{data:[2,-4,6]}]} yAxis={[{reverse:true}]}`
    ],
    ["grouped", `borderRadius={100} series={[{data:[4,3,-2]},{data:[-3,6,4]}]}`],
    [
      "minimum",
      `borderRadius={12} series={[{minBarSize:8,data:[0.01,-0.01,4]}]} yAxis={[{min:-4,max:4}]}`
    ],
    ["clip", `borderRadius={14} yAxis={[{min:2,max:8}]} series={[{data:[-2,1,5,10]}]}`],
    [
      "clip-horizontal",
      `borderRadius={14} layout="horizontal" xAxis={[{min:-8,max:-2}]} series={[{data:[-10,-5,-1,2]}]}`
    ],
    ["square", `borderRadius={0} yAxis={[{min:2,max:8}]} series={[{data:[-2,1,5,10]}]}`]
  ].map(([id, props]) =>
    bars("BarChart.borderRadius", `rounded-${id}`, props, { read: visibleBars })
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:"spans",data:[5,5,null,5,5],showMark:false}]}`,
    [
      [100, 137],
      [272, 137],
      [452, 137]
    ],
    ["line:spans:0", "line:spans:0", "line:spans:4"],
    "path-gap",
    "onLineClick"
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:"ridge",data:[8,8,8],area:true},{id:"valley",data:[3,3,3],area:true}]}`,
    [
      [160, 200],
      [390, 110]
    ],
    ["line:valley:0", "line:ridge:2"],
    "path-layers",
    "onAreaClick"
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:"curve",data:[2,8,2],area:true}]}`,
    [
      [272, 130],
      [415, 85],
      [430, 220]
    ],
    ["line:curve:1", "line:curve:1", "line:curve:2"],
    "path-curve",
    "onAreaClick"
  ),
  lines(
    "LineSeries.area",
    "lines-area-breaks",
    `series={[{area:true,data:[4,null,5,3,null,1]}]}`
  ),
  lines(
    "LineSeries.area",
    "lines-area-step-gaps",
    `series={[{area:true,curve:"step",data:[4,2,null,5,1]}]}`
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:"slope",curve:"linear",data:[2,8,2],showMark:false}]}`,
    [
      [272, 67],
      [435, 80],
      [172, 133]
    ],
    ["line:slope:1", "line:slope:1", "line:slope:1"],
    "path-slope",
    "onLineClick"
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:"hills",curve:"linear",area:true,data:[2,8,2]}]}`,
    [
      [272, 135],
      [435, 80],
      [430, 230]
    ],
    ["line:hills:1", "line:hills:1", "line:hills:2"],
    "path-hills",
    "onAreaClick"
  ),
  pointClick(
    "RadarChart",
    `radar={{max:10,metrics:["A","B","C","D"]}} series={[{id:"outer",data:[9,9,9,9]},{id:"inner",data:[5,5,5,5]}]}`,
    [
      [250, 110],
      [300, 186],
      [220, 150]
    ],
    ["radar:inner:0", "radar:outer:1", "radar:inner:3"],
    "path-overlap",
    "onAreaClick"
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:"trend",data:[5,5,5,5,5],showMark:false}]}`,
    [
      [80, 137],
      [260, 137],
      [438, 137],
      [420, 205]
    ],
    ["line:trend:0", "line:trend:2", "line:trend:4", "line:trend:4"],
    "path-line",
    "onLineClick"
  ),
  pointClick(
    "LineChart",
    `xAxis={[{scaleType:"point",data:["a","b","c","d"],reverse:true}]} yAxis={[{min:0,max:10}]} series={[{id:8,area:true,data:[8,8,8,8]}]}`,
    [
      [90, 200],
      [324, 165],
      [460, 140],
      [320, 35]
    ],
    ["line:8:3", "line:8:1", "line:8:0", "line:8:0"],
    "path-reverse",
    "onAreaClick"
  ),
  pointClick(
    "LineChart",
    `xAxis={[{scaleType:"linear",data:[0,1,9,10]}]} yAxis={[{min:0,max:10}]} series={[{id:"rate",area:true,data:[7,7,7,7]}]}`,
    [
      [170, 170],
      [300, 190],
      [475, 160]
    ],
    ["line:rate:1", "line:rate:2", "line:rate:3"],
    "path-linear",
    "onAreaClick"
  ),
  pointClick(
    "RadarChart",
    `radar={{max:10,metrics:["A","B","C","D"]}} series={[{id:"wind",data:[8,8,8,8],fillArea:true}]}`,
    [
      [250, 110],
      [291, 150],
      [250, 196],
      [202, 150],
      [310, 210]
    ],
    ["radar:wind:0", "radar:wind:1", "radar:wind:2", "radar:wind:3", "radar:wind:3"],
    "path-radar",
    "onAreaClick"
  ),
  pointClick(
    "RadarChart",
    `radar={{startAngle:90,max:10,metrics:["A","B","C","D"]}} series={[{id:4,data:[8,8,8,8]}]}`,
    [
      [295, 140],
      [248, 188],
      [248, 106]
    ],
    ["radar:4:0", "radar:4:1", "radar:4:3"],
    "path-rotated",
    "onAreaClick"
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:"trend",data:[1,null,5,8,6],showMark:true}]}`,
    [
      [272, 137],
      [376, 67]
    ],
    ["line:trend:2", "line:trend:3"]
  ),
  pointClick(
    "LineChart",
    `yAxis={[{min:0,max:10}]} series={[{id:7,shape:"square",data:[1,5,6],showMark:true}]}`,
    [[272, 137]],
    ["line:7:1"],
    "line-square"
  ),
  pointClick(
    "ScatterChart",
    `xAxis={[{min:0,max:10}]} yAxis={[{min:0,max:10}]} series={[{id:"cloud",markerSize:12,data:[{x:2,y:8},{x:5,y:5},{x:8,y:2}]}]}`,
    [
      [397, 208],
      [148, 67]
    ],
    ["scatter:cloud:2", "scatter:cloud:0"]
  ),
  pointClick(
    "RadarChart",
    `radar={{max:10,metrics:["A","B","C","D"]}} series={[{id:"wind",data:[5,6,8,4]}]}`,
    [
      [322, 150],
      [250, 246]
    ],
    ["radar:wind:1", "radar:wind:2"]
  ),
  pointClick(
    "PieChart",
    `series={[{id:"split",innerRadius:40,arcLabel:"formattedValue",valueFormatter:(item,context)=>context.dataIndex+"/"+item.value,data:[{id:"a",value:5,color:"red"},{id:"b",value:5,color:"blue"}]}]}`,
    [
      [350, 150],
      [150, 150]
    ],
    ["pie:split:0:a:0:5:0/5:red", "pie:split:1:b:1:5:1/5:blue"]
  ),
  pointClick(
    "PieChart",
    `series={[{data:[{value:1000,color:"red"},{value:1000,color:"blue"}]}]}`,
    [[150, 150]],
    [
      "pie:auto-generated-id-0:1:auto-generated-pie-id-auto-generated-id-0-1:1:1000:1,000:blue"
    ],
    "pie-ids"
  ),
  {
    ...pointClick(
      "PieChart",
      `series={[{id:9,outerRadius:60,data:[{value:4,color:"red"},{value:4,color:"blue"}]},{id:"outer",innerRadius:80,outerRadius:135,data:[{value:4,color:"green"},{value:4,color:"pink"}]}]}`,
      [
        [320, 150],
        [285, 150],
        [355, 150]
      ],
      [
        "ready",
        "pie:9:0:auto-generated-pie-id-9-0:0:4:4:red",
        "pie:outer:0:auto-generated-pie-id-outer-0:0:4:4:green"
      ],
      "pie-rings"
    ),
    feature: "PieSeries.id"
  },
  pies(
    "PieSeries.valueFormatter",
    "pie-formatter-context",
    `series={[{id:"sale",data:[{value:4,label:"A"},{value:6,label:"B"}],arcLabel:"formattedValue",valueFormatter:(item,context)=>context.dataIndex+"-"+item.label+"-"+item.value}]}`
  ),
  {
    id: "x-charts-bar-click-rounded",
    feature: "BarChart.onItemClick",
    imports: ["useState"],
    materialImports: ["BarChart"],
    source: `function App(){const [message,setMessage]=useState("ready"); return <div id="probe"><span id="message">{message}</span><BarChart ${size} borderRadius={12} series={[{id:"north",data:[2,null,-4]},{id:"south",data:[3,6,1]}]} onItemClick={(event,item)=>setMessage(item.type+":"+item.seriesId+":"+item.dataIndex)} /></div>;}`,
    steps: [{ at: [771, 225] }, { at: [553, 137] }],
    read: (node: HTMLElement) => node.querySelector("#message")!.textContent!,
    expected: ["ready", "bar:north:2", "bar:south:0"]
  },
  bars(
    "XAxis.tickInterval",
    "category-direct-band",
    `xAxis={[{scaleType:"band",data:[0,1,2,3],reverse:true,tickInterval:[3,1]}]} series={[{data:[5,1,4,2]}]}`
  ),
  lines(
    "LineChart.yAxis",
    "category-direct-point",
    `xAxis={[{scaleType:"point",data:[0,1,2,3],reverse:true}]} yAxis={[{min:0,max:8,reverse:true}]} series={[{data:[5,1,4,2],showMark:true}]}`
  ),
  bars(
    "XAxis.colorMap",
    "category-direct-color",
    `xAxis={[{scaleType:"band",data:[0,1,2,3],colorMap:{type:"ordinal",colors:["red","blue"]}}]} series={[{data:[4,3,2,1]}]}`
  ),
  lines(
    "XAxis.data",
    "category-direct-irregular",
    `xAxis={[{scaleType:"point",data:[0,1,2,5]}]} series={[{data:[2,1,5,3],showMark:true}]}`
  ),
  bars("BarChart", "bars", one),
  bars("BarChart.series", "bars-side-by-side", `${two} ${names}`),
  bars("BarChart.layout", "bars-level", `${two} layout="horizontal"`),
  bars(
    "BarSeries.layout",
    "bars-level-by-series",
    `series={[{ data: [4, 3, 5], layout: "horizontal" }]} yAxis={[{ data: ["One", "Two", "Three"] }]}`
  ),
  bars("BarChart.width", "size", `width={333} height={210} ${two} ${names}`),
  bars("BarChart.height", "size-high", `width={260} height={640} ${two} ${names}`),
  bars("BarChart.margin", "margin", `${one} margin={{ left: 50, top: 5 }}`),
  bars("BarChart.margin", "margin-number", `${one} margin={7}`),
  bars(
    "BarChart.grid",
    "grid",
    `${two} ${names} grid={{ horizontal: true, vertical: true }}`
  ),
  bars(
    "BarChart.xAxis",
    "axis-numbers-as-names",
    `${one} xAxis={[{ data: [2019, 2020, 2021] }]}`
  ),
  bars(
    "BarChart.yAxis",
    "axis-second",
    `series={[{ data: [4, 3, 5] }, { data: [1000, 6000, 3000], yAxisId: "b" }]} ${names} yAxis={[{ id: "a" }, { id: "b", position: "right", width: 60 }]}`
  ),
  bars(
    "BarSeries.xAxisId",
    "axis-second-level",
    `layout="horizontal" series={[{ data: [4, 3, 5] }, { data: [10, 60, 30], xAxisId: "b" }]} xAxis={[{ id: "a" }, { id: "b", position: "top" }]}`
  ),
  bars(
    "BarChart.dataset",
    "dataset",
    `dataset={[{ n: "x", v: 1, w: 5 }, { n: "y", v: 2, w: 3 }]} xAxis={[{ dataKey: "n" }]} series={[{ dataKey: "v" }, { dataKey: "w" }]}`
  ),
  bars(
    "BarSeries.dataKey",
    "dataset-missing-values",
    `dataset={[{ n: "x", v: 1 }, { n: "y" }, { n: "z", v: 3 }]} xAxis={[{ dataKey: "n" }]} series={[{ dataKey: "v" }]}`
  ),
  bars(
    "BarSeries.valueGetter",
    "dataset-getter",
    `dataset={[{ v: 1 }, { v: 2 }]} xAxis={[{ valueGetter: (row) => "n" + row.v }]} series={[{ valueGetter: (row) => row.v * 10 }]}`
  ),
  bars("BarChart.colors", "colors", `${two} colors={["#112233", "#445566"]}`),
  bars(
    "BarSeries.color",
    "series-color",
    `series={[{ data: [1], color: "#abcdef" }, { data: [2] }]}`
  ),
  bars(
    "BarChart.hideLegend",
    "legend",
    `series={[{ data: [1], label: "First" }, { data: [2] }, { data: [3], label: "Third" }]}`,
    { read: legend }
  ),
  bars(
    "BarChart.hideLegend",
    "legend-hidden",
    `hideLegend series={[{ data: [1], label: "First" }]}`,
    { read: legend }
  ),
  bars(
    "BarSeries.label",
    "legend-label-function",
    `series={[{ data: [1], label: (place) => "In " + place }]}`,
    { read: legend }
  ),
  bars(
    "BarSeries.id",
    "series-id",
    `series={[{ data: [1], id: "mine", label: "First" }]}`,
    { read: legend }
  ),
  bars("BarChart.loading", "loading", `loading ${one}`),
  bars("BarSeries.data", "no-values", `series={[{ data: [] }]} xAxis={[{ data: [] }]}`),
  bars("BarSeries.data", "one-value", `series={[{ data: [7] }]}`),
  bars("BarSeries.data", "one-negative-value", `series={[{ data: [-7] }]}`),
  bars("BarSeries.data", "nulls", `series={[{ data: [null, 2, null] }]}`),
  bars("BarSeries.data", "all-zero", `series={[{ data: [0, 0] }]}`),
  bars("BarSeries.data", "negative-only", `series={[{ data: [-4, -3.5, -5] }]}`),
  bars(
    "BarSeries.data",
    "tiny-values",
    `series={[{ data: [0.0012, 0.0034, 0.0021] }]}`
  ),
  bars(
    "BarSeries.data",
    "large-values",
    `series={[{ data: [1234567, 2345678, 987654] }]} yAxis={[{ width: 80 }]}`
  ),
  bars("BarSeries.data", "decimals", `series={[{ data: [0.1, 0.25, 0.37] }]}`),
  bars("BarSeries.stack", "stacked", stack("")),
  bars(
    "BarSeries.stack",
    "stacked-groups",
    stack(
      "",
      `, { data: [6, 1, 2], stack: "b" }, { data: [1, 1, 1], stack: "b" }, { data: [3, 3, 3] }`
    )
  ),
  bars(
    "BarSeries.stack",
    "stacked-level",
    stack("").replace("xAxis", `layout="horizontal" yAxis`)
  ),
  bars(
    "BarSeries.stackOffset",
    "stacked-percent",
    `series={[{ data: [4, 3, 5], stack: "a", stackOffset: "expand" }, { data: [1, 6, 3], stack: "a" }]} ${names}`
  ),
  bars("BarSeries.stackOffset", "stacked-none", stack(`stackOffset: "none"`)),
  bars(
    "BarSeries.stackOffset",
    "stacked-silhouette",
    stack(`stackOffset: "silhouette"`)
  ),
  ...["none", "reverse", "ascending", "descending", "appearance", "insideOut"].map(
    (order) =>
      bars(
        "BarSeries.stackOrder",
        `stack-order-${order}`,
        `series={[{ data: [4, 1, 5], stack: "a", stackOrder: "${order}" }, { data: [9, 6, 3], stack: "a" }, { data: [2, 2, 3], stack: "a" }, { data: [1, 8, 3], stack: "a" }]}`
      )
  ),
  bars("BarSeries.baseline", "baseline", `series={[{ data: [4, 3, 5], baseline: 4 }]}`),
  bars(
    "BarSeries.baseline",
    "baseline-min",
    `series={[{ data: [4, 3, 5], baseline: "min" }]}`
  ),
  bars(
    "BarSeries.baseline",
    "baseline-max",
    `series={[{ data: [4, 3, 5], baseline: "max" }]}`
  ),
  bars("BarSeries.baseline", "baseline-stacked", stack("baseline: 1")),
  bars("BarSeries.baseline", "baseline-stacked-min", stack(`baseline: "min"`)),
  bars(
    "BarSeries.minBarSize",
    "least-size",
    `series={[{ data: [1000, 1, -1, 0], minBarSize: 10 }]}`
  ),
  bars(
    "BarSeries.minBarSize",
    "least-size-level",
    `layout="horizontal" series={[{ data: [1000, 1, -1, 0], minBarSize: 10 }]}`
  ),
  bars(
    "BarSeries.barLabel",
    "labels",
    `series={[{ data: [4, 0, -5], barLabel: "value" }]}`
  ),
  bars(
    "BarSeries.barLabel",
    "labels-function",
    `series={[{ data: [4, 3, 5], barLabel: (item, { bar }) => bar.height > 150 ? item.value + "!" : null }]}`
  ),
  bars(
    "BarSeries.barLabelPlacement",
    "labels-outside",
    `series={[{ data: [4, 3, -5], barLabel: "value", barLabelPlacement: "outside" }]}`
  ),
  bars(
    "BarSeries.barLabelPlacement",
    "labels-outside-level",
    `layout="horizontal" series={[{ data: [4, 3, -5], barLabel: "value", barLabelPlacement: "outside" }]}`
  ),
  bars(
    "BarSeries.yAxisId",
    "axis-by-name",
    `series={[{ data: [40, 30], yAxisId: "b" }]} yAxis={[{ id: "a", position: "none" }, { id: "b", position: "left" }]}`
  ),
  bars("BarSeries.type", "series-type", `series={[{ type: "bar", data: [4, 3] }]}`),
  bars(
    "XAxis.data",
    "same-name-twice",
    `${one} xAxis={[{ data: ["One", "Two", "One"] }]}`
  ),
  bars(
    "XAxis.data",
    "long-names",
    `${one} xAxis={[{ data: ["A name that is much too long to stand under its own bar in any chart of this size", "B", "Another name that is far too long for the little room that is left to it here"] }]}`
  ),
  bars(
    "XAxis.data",
    "many-names",
    `series={[{ data: Array.from({ length: 60 }, (_, i) => i % 7) }]} xAxis={[{ data: Array.from({ length: 60 }, (_, i) => "N" + i) }]}`,
    {
      // Which labels fit is up to the font. The first one always does.
      read: (node) => {
        const labels = [...node.querySelectorAll("text")].map(
          (text) => text.textContent!
        );
        const shown = labels.filter((label) => label.startsWith("N"));
        return `${shown[0]} ${shown.length > 10 && shown.length < 30}`;
      }
    }
  ),
  bars(
    "XAxis.valueFormatter",
    "names-formatted",
    axis(
      `valueFormatter: (value, { location }) => location === "tick" ? value[0] : value`
    )
  ),
  bars(
    "YAxis.valueFormatter",
    "numbers-formatted",
    values(`valueFormatter: (value, context) => context.defaultTickLabel + " kg"`)
  ),
  bars("XAxis.label", "title-x", axis(`label: "Names"`)),
  bars("YAxis.label", "title-y", values(`label: "Amount"`)),
  bars("YAxis.label", "title-y-right", values(`label: "Amount", position: "right"`)),
  bars("XAxis.label", "title-x-top", axis(`label: "Names", position: "top"`)),
  bars(
    "XAxis.labelStyle",
    "title-style",
    axis(`label: "Names", labelStyle: { fontSize: 11, textAnchor: "start" }`)
  ),
  bars("XAxis.position", "axis-top", axis(`position: "top"`)),
  bars("XAxis.position", "axis-none", axis(`position: "none"`)),
  bars("YAxis.position", "axis-right", values(`position: "right"`)),
  bars("XAxis.height", "axis-height", axis("height: 60")),
  bars("YAxis.width", "axis-width", values("width: 90")),
  bars("XAxis.reverse", "reverse-names", axis("reverse: true")),
  bars("YAxis.reverse", "reverse-numbers", values("reverse: true")),
  bars(
    "YAxis.reverse",
    "reverse-level",
    `layout="horizontal" ${two} yAxis={[{ reverse: true }]} xAxis={[{ reverse: true }]}`.replace(
      "yAxis={[{ ",
      `yAxis={[{ data: ["One", "Two", "Three"], `
    )
  ),
  bars("XAxis.categoryGapRatio", "gap-names", axis("categoryGapRatio: 0.5")),
  bars("XAxis.barGapRatio", "gap-bars", axis("barGapRatio: 1")),
  bars(
    "XAxis.barGapRatio",
    "gap-bars-none",
    axis("barGapRatio: 0, categoryGapRatio: 0")
  ),
  bars("XAxis.tickPlacement", "ticks-middle", axis(`tickPlacement: "middle"`)),
  bars("XAxis.tickPlacement", "ticks-start", axis(`tickPlacement: "start"`)),
  bars("XAxis.tickPlacement", "ticks-end", axis(`tickPlacement: "end"`)),
  bars(
    "XAxis.tickLabelPlacement",
    "labels-at-ticks",
    axis(`tickLabelPlacement: "tick"`)
  ),
  bars("XAxis.tickInterval", "ticks-chosen", axis(`tickInterval: ["Two"]`)),
  bars(
    "XAxis.tickInterval",
    "ticks-chosen-by-function",
    axis("tickInterval: (value, index) => index > 0")
  ),
  bars(
    "YAxis.tickInterval",
    "ticks-chosen-numbers",
    values("tickInterval: [0, 2.5, 5]")
  ),
  bars("XAxis.tickSpacing", "ticks-spaced", axis("tickSpacing: 200")),
  bars(
    "XAxis.tickLabelInterval",
    "labels-chosen",
    axis("tickLabelInterval: (value, index) => index !== 1")
  ),
  bars(
    "YAxis.tickLabelInterval",
    "labels-chosen-numbers",
    values("tickLabelInterval: (value) => value >= 0")
  ),
  bars("XAxis.tickLabelMinGap", "labels-apart", axis("tickLabelMinGap: 200")),
  bars(
    "XAxis.tickLabelStyle",
    "labels-turned",
    axis(`height: 70, tickLabelStyle: { angle: 45, fontSize: 10 }`)
  ),
  bars(
    "XAxis.tickLabelStyle",
    "labels-turned-back",
    axis(`height: 70, tickLabelStyle: { angle: -45, textAnchor: "end" }`)
  ),
  bars(
    "YAxis.tickLabelStyle",
    "labels-small",
    values("tickLabelStyle: { fontSize: 9 }")
  ),
  bars("XAxis.tickSize", "ticks-long", axis("tickSize: 12, height: 40")),
  bars("YAxis.tickSize", "ticks-long-numbers", values("tickSize: 12")),
  bars("XAxis.disableTicks", "ticks-none", axis("disableTicks: true")),
  bars(
    "YAxis.disableLine",
    "line-none",
    values("disableLine: true, disableTicks: true")
  ),
  bars("YAxis.min", "least-number", values("min: -10")),
  bars("YAxis.max", "greatest-number", values("max: 7.5")),
  bars("YAxis.min", "least-number-beyond", values("min: 20", one)),
  bars("YAxis.domainLimit", "numbers-strict", values(`domainLimit: "strict"`)),
  bars("YAxis.tickNumber", "ticks-many", values("tickNumber: 20")),
  bars("YAxis.tickNumber", "ticks-few", values("tickNumber: 2")),
  bars("YAxis.tickMinStep", "steps-least", values("tickMinStep: 4")),
  bars("YAxis.tickMaxStep", "steps-most", values("tickMaxStep: 0.5")),
  bars("YAxis.scaleType", "scale-linear", values(`scaleType: "linear"`)),
  bars("XAxis.scaleType", "scale-band", axis(`scaleType: "band"`)),
  bars("XAxis.id", "axis-id", axis(`id: "names"`), {
    read: (node) =>
      node.querySelector(".MuiChartsAxis-bottom")!.getAttribute("data-axis-id")!
  }),
  bars("BarChart.className", "class-name", `className="mine" ${one}`, {
    read: (node) => String(!!node.querySelector(".mine"))
  }),
  bars("BarChart.title", "title", `title="Sales" ${one}`, {
    read: (node) =>
      node.querySelector(".MuiChartsLayerContainer-root")!.getAttribute("aria-label")!
  }),
  bars("BarChart.desc", "description", `desc="By month" ${one}`, {
    read: (node) => {
      const chart = node.querySelector(".MuiChartsLayerContainer-root")!;
      return document.getElementById(chart.getAttribute("aria-describedby")!)!
        .textContent!;
    }
  }),
  lines("LineChart", "lines", `series={[{ data: [4, 3, 5] }]}`),
  lines(
    "LineChart.series",
    "lines-two",
    `series={[{ data: [4, 3, 5], label: "One" }, { data: [1, 6, 3], label: "Two" }]}`
  ),
  lines(
    "LineChart.xAxis",
    "lines-band",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "band" }]}`
  ),
  lines(
    "LineChart.xAxis",
    "lines-linear-x",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ scaleType: "linear", min: 0, data: [10, 20, 30] }]}`
  ),
  lines(
    "LineSeries.area",
    "lines-area",
    `series={[{ data: [4, 3, 5] }, { data: [1, 6, 3], area: true }]}`
  ),
  lines("LineSeries.stack", "lines-stacked", lineStack()),
  lines("LineSeries.area", "lines-stacked-area", lineStack(", area: true")),
  lines(
    "LineSeries.stackOffset",
    "lines-percent",
    lineStack(", area: true", `, stackOffset: "expand"`)
  ),
  lines(
    "LineSeries.stackOffset",
    "lines-percent-lines",
    lineStack("", `, stackOffset: "expand"`)
  ),
  lines(
    "LineSeries.area",
    "lines-area-false",
    `series={[{ data: [4, 3, 5] }, { data: [1, 6, 3], area: false }]}`
  ),
  lines(
    "LineSeries.stackOrder",
    "lines-stack-order",
    lineStack("", `, stackOrder: "descending"`)
  ),
  lines(
    "LineSeries.data",
    "lines-gap",
    `series={[{ data: [4, null, 5] }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "point" }]}`
  ),
  lines(
    "LineSeries.connectNulls",
    "lines-connected",
    `series={[{ data: [4, null, 5], connectNulls: true }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "point" }]}`
  ),
  lines(
    "LineSeries.curve",
    "lines-curve-linear",
    `series={[{ data: [4, 3, 5], curve: "linear" }]}`
  ),
  lines(
    "LineSeries.curve",
    "lines-curve-step",
    `series={[{ data: [4, 3, 5], curve: "step" }]}`
  ),
  lines(
    "LineSeries.showMark",
    "lines-marks",
    `series={[{ data: [4, 3, 5], showMark: true }]}`
  ),
  lines(
    "LineSeries.shape",
    "lines-marks-square",
    `series={[{ data: [4, 3, 5] }, { data: [1, 6, 3], showMark: true }]}`
  ),
  lines(
    "LineSeries.baseline",
    "lines-baseline",
    `series={[{ data: [4, 3, 5], area: true, baseline: 2 }]}`
  ),
  lines(
    "LineChart.dataset",
    "lines-dataset",
    `dataset={[{ n: "x", v: 1, w: 5 }, { n: "y", v: 2, w: 3 }]} xAxis={[{ dataKey: "n", scaleType: "point" }]} series={[{ dataKey: "v", label: "V" }, { dataKey: "w" }]}`
  ),
  lines(
    "LineSeries.valueGetter",
    "lines-getter",
    `dataset={[{ v: 1 }, { v: 2 }]} xAxis={[{ data: ["A", "B"], scaleType: "point" }]} series={[{ valueGetter: (row) => row.v * 10 }]}`
  ),
  lines(
    "LineChart.colors",
    "lines-colors",
    `series={[{ data: [4, 3, 5] }, { data: [1, 6, 3], area: true }]} colors={["#112233", "#445566"]}`
  ),
  lines(
    "LineSeries.color",
    "lines-color",
    `series={[{ data: [4, 3, 5], color: "#abcdef" }, { data: [1, 6, 3] }]}`
  ),
  lines(
    "LineChart.hideLegend",
    "lines-legend",
    `series={[{ data: [1, 2], label: "First" }, { data: [2, 1], label: "Second" }]}`,
    { read: legend }
  ),
  lines(
    "LineChart.hideLegend",
    "lines-legend-hidden",
    `hideLegend series={[{ data: [1, 2], label: "First" }]}`,
    { read: legend }
  ),
  lines(
    "LineChart.margin",
    "lines-margin",
    `series={[{ data: [4, 3, 5] }]} margin={{ left: 50, top: 5 }}`
  ),
  lines(
    "LineChart.grid",
    "lines-grid",
    `series={[{ data: [4, 3, 5] }]} grid={{ horizontal: true, vertical: true }}`
  ),
  lines(
    "LineChart.title",
    "lines-title",
    `title="Sales" series={[{ data: [4, 3, 5] }]}`,
    {
      read: (node) =>
        node.querySelector(".MuiChartsLayerContainer-root")!.getAttribute("aria-label")!
    }
  ),
  lines(
    "LineChart.loading",
    "lines-loading",
    `loading series={[{ data: [4, 3, 5] }]}`,
    {}
  ),
  lines(
    "LineSeries.yAxisId",
    "lines-second-axis",
    `series={[{ data: [4, 3, 5] }, { data: [1000, 6000, 3000], yAxisId: "b" }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "point" }]} yAxis={[{ id: "a" }, { id: "b", position: "right", width: 60 }]}`
  ),
  lines(
    "LineSeries.xAxisId",
    "lines-second-level",
    `series={[{ data: [4, 3, 5] }, { data: [1, 6, 3], xAxisId: "b" }]} xAxis={[{ id: "a" }, { id: "b", position: "top", scaleType: "point", data: ["A", "B"] }]}`
  ),
  lines("LineSeries.type", "lines-type", `series={[{ type: "line", data: [4, 3] }]}`),
  {
    id: "x-charts-mixed",
    feature: "LineSeries.type",
    materialImports: [
      "ChartsContainer",
      "BarPlot",
      "LinePlot",
      "ChartsXAxis",
      "ChartsYAxis",
      "ChartsGrid"
    ],
    source: `function App() { return <div id="probe"><ChartsContainer width={500} height={300} skipAnimation series={[{ type: "bar", data: [4, 3, 5], label: "Bars" }, { type: "line", data: [1, 6, 3], label: "Line" }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "band" }]}><ChartsGrid horizontal /><BarPlot /><LinePlot /><ChartsXAxis position="bottom" axisId="defaultized-x-axis-0" /><ChartsYAxis position="left" axisId="DEFAULT_Y_AXIS_KEY" /></ChartsContainer></div>; }`,
    read: drawing,
    expected: []
  },
  {
    id: "x-charts-mixed-stacked",
    feature: "LineSeries.stack",
    materialImports: [
      "ChartsContainer",
      "BarPlot",
      "LinePlot",
      "AreaPlot",
      "ChartsXAxis",
      "ChartsYAxis"
    ],
    source: `function App() { return <div id="probe"><ChartsContainer width={500} height={300} skipAnimation series={[{ type: "bar", data: [4, 3, 5], stack: "s" }, { type: "bar", data: [1, 6, 3], stack: "s" }, { type: "line", data: [1, 6, 3], area: true, label: "Line" }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "band" }]} yAxis={[{ max: 20 }]}><BarPlot /><AreaPlot /><LinePlot /><ChartsXAxis position="bottom" axisId="defaultized-x-axis-0" /><ChartsYAxis position="left" axisId="defaultized-y-axis-0" /></ChartsContainer></div>; }`,
    read: drawing,
    expected: []
  },
  bars(
    "YAxis.data",
    "level-names",
    `layout="horizontal" series={[{ data: [4, 3, 5] }]} yAxis={[{ data: ["A", "B", "C"] }]}`,
    {
      read: (node) =>
        node.querySelector(".MuiChartsAxis-left")!.getAttribute("data-axis-id")!
    }
  ),
  bars(
    "YAxis.dataKey",
    "level-dataset",
    `layout="horizontal" dataset={[{ n: "x", v: 1 }, { n: "y", v: 2 }]} yAxis={[{ dataKey: "n" }]} series={[{ dataKey: "v" }]}`
  ),
  bars(
    "YAxis.valueGetter",
    "level-getter",
    `layout="horizontal" dataset={[{ v: 1 }, { v: 2 }]} yAxis={[{ valueGetter: (row) => "n" + row.v }]} series={[{ valueGetter: (row) => row.v * 10 }]}`,
    {
      read: (node) =>
        [...node.querySelectorAll(".MuiChartsAxis-tickLabel")].some((text) =>
          text.textContent!.startsWith("n")
        ) + ""
    }
  ),
  bars(
    "YAxis.id",
    "level-by-name",
    `layout="horizontal" series={[{ data: [4, 3], yAxisId: "b" }]} yAxis={[{ id: "a", data: ["P", "Q"] }, { id: "b", data: ["A", "B"], position: "right" }]}`,
    {
      read: (node) =>
        node.querySelector(".MuiChartsAxis-right")!.getAttribute("data-axis-id")!
    }
  ),
  bars(
    "YAxis.id",
    "axes-both-sides",
    `series={[{ data: [4, 3, 5], yAxisId: "a" }, { data: [400, 300, 500], yAxisId: "b" }]} ${names} yAxis={[{ id: "a" }, { id: "b", position: "right", label: "Deep" }]}`,
    {
      read: (node) =>
        [
          !!node.querySelector(".MuiChartsAxis-left"),
          !!node.querySelector(".MuiChartsAxis-right"),
          [...node.querySelectorAll(".MuiChartsAxis-right text")].map(
            (text) => text.textContent
          )
        ].join(" ")
    }
  ),
  bars(
    "XAxis.id",
    "axes-top-and-bottom",
    `series={[{ data: [4, 3, 5], xAxisId: "a" }, { data: [40, 30, 50], xAxisId: "b" }]} xAxis={[{ id: "a", scaleType: "band", data: ["P", "Q", "R"] }, { id: "b", scaleType: "band", data: ["U", "V", "W"], position: "top", label: "Wide" }]} yAxis={[{ id: "shared" }]}`,
    {
      read: (node) =>
        [
          !!node.querySelector(".MuiChartsAxis-bottom"),
          !!node.querySelector(".MuiChartsAxis-top"),
          [...node.querySelectorAll(".MuiChartsAxis-top text")].map(
            (text) => text.textContent
          )
        ].join(" ")
    }
  ),
  bars(
    "YAxis.labelStyle",
    "level-title-style",
    `layout="horizontal" series={[{ data: [4, 3, 5] }]} yAxis={[{ data: ["A", "B", "C"], label: "Names", labelStyle: { fontSize: 11, textAnchor: "start" } }]}`
  ),
  bars(
    "YAxis.disableTicks",
    "level-ticks-none",
    `layout="horizontal" series={[{ data: [4, 3, 5] }]} yAxis={[{ data: ["A", "B", "C"], disableTicks: true }]}`
  ),
  bars(
    "YAxis.tickPlacement",
    "level-ticks-end",
    `layout="horizontal" series={[{ data: [4, 3, 5] }]} yAxis={[{ data: ["A", "B", "C"], tickPlacement: "end" }]}`
  ),
  bars(
    "YAxis.tickLabelPlacement",
    "level-labels-at-ticks",
    `layout="horizontal" series={[{ data: [4, 3, 5] }]} yAxis={[{ data: ["A", "B", "C"], tickLabelPlacement: "tick" }]}`
  ),
  bars(
    "YAxis.tickSpacing",
    "level-ticks-spaced",
    `layout="horizontal" series={[{ data: Array.from({ length: 40 }, (_, i) => i % 5) }]} yAxis={[{ data: Array.from({ length: 40 }, (_, i) => "N" + i), tickSpacing: 200 }]}`,
    {
      read: (node) => {
        const labels = [...node.querySelectorAll("text")].map(
          (text) => text.textContent!
        );
        const shown = labels.filter((label) => label.startsWith("N"));
        return `${shown[0]} ${shown.length > 2 && shown.length < 20}`;
      }
    }
  ),
  bars(
    "YAxis.categoryGapRatio",
    "level-gaps",
    `layout="horizontal" series={[{ data: [4, 3, 5] }]} yAxis={[{ data: ["A", "B", "C"], categoryGapRatio: 0.5 }]}`
  ),
  bars(
    "YAxis.barGapRatio",
    "level-bar-gaps",
    `layout="horizontal" series={[{ data: [4, 3, 5] }, { data: [1, 6, 3] }]} yAxis={[{ data: ["A", "B", "C"], barGapRatio: 1 }]}`
  ),
  lines(
    "XAxis.dataKey",
    "lines-x-dataset",
    `dataset={[{ n: "A", v: 4 }, { n: "B", v: 3 }]} xAxis={[{ dataKey: "n", scaleType: "point" }]} series={[{ dataKey: "v" }]}`
  ),
  lines(
    "XAxis.valueGetter",
    "lines-x-getter",
    `dataset={[{ v: 1 }, { v: 2 }]} xAxis={[{ data: ["A", "B"], scaleType: "point", valueGetter: (row) => "n" + row.v }]} series={[{ data: [4, 3] }]}`
  ),
  lines(
    "XAxis.min",
    "lines-x-min",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ scaleType: "linear", data: [10, 20, 30], min: 12 }]}`
  ),
  lines(
    "XAxis.max",
    "lines-x-max",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ scaleType: "linear", data: [10, 20, 30], max: 28 }]}`
  ),
  lines(
    "XAxis.domainLimit",
    "lines-x-strict",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ scaleType: "linear", data: [10, 20, 30], domainLimit: "strict" }]}`
  ),
  lines(
    "XAxis.tickNumber",
    "lines-x-ticks",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ scaleType: "linear", data: [10, 20, 30], tickNumber: 8 }]}`
  ),
  lines(
    "XAxis.tickMinStep",
    "lines-x-steps-least",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ scaleType: "linear", data: [10, 20, 30], tickMinStep: 6 }]}`
  ),
  lines(
    "XAxis.tickMaxStep",
    "lines-x-steps-most",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ scaleType: "linear", data: [10, 20, 30], tickMaxStep: 4 }]}`
  ),
  lines(
    "XAxis.disableLine",
    "lines-x-line-none",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "point", disableLine: true, disableTicks: true }]}`
  ),
  lines(
    "XAxis.disableTicks",
    "lines-x-ticks-none",
    `series={[{ data: [4, 3, 5] }]} xAxis={[{ data: ["A", "B", "C"], scaleType: "point", disableTicks: true }]}`
  ),

  scatters(
    "ScatterChart",
    "scatter",
    `series={[{ label: "A", data: [{ x: 1, y: 4 }, { x: 2, y: 7 }, { x: 3, y: 5 }] }]}`
  ),
  scatters(
    "ScatterSeries.data",
    "scatter-two",
    `series={[{ label: "A", data: [{ x: 1, y: 4 }] }, { label: "B", data: [{ x: 2, y: 7 }, { x: 3, y: 5 }] }]}`
  ),
  scatters(
    "ScatterSeries.markerSize",
    "scatter-bubbles",
    `series={[{ label: "A", markerSize: 12, data: [{ x: 1, y: 4 }, { x: 2, y: 7 }] }, { label: "B", markerSize: 8, data: [{ x: 3, y: 5 }] }]}`
  ),
  scatters(
    "ScatterChart.zAxis",
    "scatter-z",
    `zAxis={[{ id: "z", min: 0, max: 10 }]} series={[{ label: "A", markerSize: 12, data: [{ x: 1, y: 4, z: 2 }, { x: 2, y: 7, z: 8 }] }]}`
  ),
  scatters(
    "ScatterChart.colors",
    "scatter-colors",
    `series={[{ label: "A", data: [{ x: 1, y: 4 }] }, { label: "B", data: [{ x: 2, y: 7 }] }]} colors={["#112233", "#445566"]}`
  ),
  scatters(
    "ScatterSeries.color",
    "scatter-color",
    `series={[{ label: "A", color: "#abcdef", data: [{ x: 1, y: 4 }, { x: 2, y: 7 }] }]}`
  ),
  scatters(
    "ScatterChart.hideLegend",
    "scatter-legend",
    `series={[{ label: "A", data: [{ x: 1, y: 4 }] }, { label: "B", data: [{ x: 2, y: 7 }] }]}`,
    { read: legend }
  ),
  scatters(
    "ScatterChart.xAxis",
    "scatter-x-ends",
    `series={[{ label: "A", data: [{ x: 1, y: 4 }, { x: 2, y: 7 }] }]} xAxis={[{ min: 0, max: 4 }]}`
  ),
  scatters(
    "ScatterChart.grid",
    "scatter-grid",
    `series={[{ label: "A", data: [{ x: 1, y: 4 }, { x: 2, y: 7 }] }]} grid={{ horizontal: true, vertical: true }}`
  ),
  scatters(
    "ScatterChart.title",
    "scatter-title",
    `title="Points" series={[{ label: "A", data: [{ x: 1, y: 4 }] }]}`,
    {
      read: (node) =>
        node.querySelector(".MuiChartsLayerContainer-root")!.getAttribute("aria-label")!
    }
  ),
  pies(
    "PieChart",
    "pie",
    `series={[{ data: [{ id: "a", value: 10, label: "A" }, { id: "b", value: 15, label: "B" }, { id: "c", value: 7, label: "C" }] }]}`
  ),
  pies(
    "PieSeries.data",
    "pie-two",
    `series={[{ data: [{ value: 4, label: "X" }, { value: 6, label: "Y" }] }]}`
  ),
  pies(
    "PieSeries.innerRadius",
    "pie-ring",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], innerRadius: 40 }]}`
  ),
  pies(
    "PieSeries.innerRadius",
    "pie-ring-part",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], innerRadius: "50%" }]}`
  ),
  pies(
    "PieSeries.outerRadius",
    "pie-outer",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], outerRadius: 100 }]}`
  ),
  pies(
    "PieSeries.paddingAngle",
    "pie-padding",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }, { value: 7, label: "C" }], paddingAngle: 8 }]}`
  ),
  pies(
    "PieSeries.startAngle",
    "pie-start",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], startAngle: 90 }]}`
  ),
  pies(
    "PieSeries.endAngle",
    "pie-arc",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], endAngle: 180 }]}`
  ),
  pies(
    "PieSeries.arcLabel",
    "pie-labels",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], arcLabel: "label" }]}`
  ),
  pies(
    "PieSeries.arcLabel",
    "pie-labels-value",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], arcLabel: "value" }]}`
  ),
  pies(
    "PieSeries.arcLabelRadius",
    "pie-label-radius",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], arcLabel: "value", arcLabelRadius: 60 }]}`
  ),
  pies(
    "PieSeries.valueFormatter",
    "pie-formatter",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], arcLabel: "formattedValue", valueFormatter: (item) => item.value + "!" }]}`
  ),
  pies(
    "PieChart.colors",
    "pie-colors",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }] }]} colors={["#112233", "#445566"]}`
  ),
  pies(
    "PieSeries.color",
    "pie-color",
    `series={[{ data: [{ value: 10, label: "A", color: "#abcdef" }, { value: 15, label: "B" }] }]}`
  ),
  pies(
    "PieSeries.cx",
    "pie-center",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B" }], cx: 120, cy: "70%" }]}`
  ),
  pies(
    "PieChart.hideLegend",
    "pie-legend-hidden",
    `hideLegend series={[{ data: [{ value: 10, label: "A" }] }]}`
  ),
  pies(
    "PieChart.hideLegend",
    "pie-legend",
    `series={[{ data: [{ value: 10, label: "A" }, { value: 15, label: "B", color: "#abcdef" }] }]}`,
    { read: legend }
  ),
  pies(
    "PieChart.margin",
    "pie-margin",
    `series={[{ data: [{ value: 10, label: "A" }] }]} margin={{ left: 40, top: 30 }}`
  ),
  pies(
    "PieChart.title",
    "pie-title",
    `title="Shares" series={[{ data: [{ value: 10, label: "A" }] }]}`,
    {
      read: (node) =>
        node.querySelector(".MuiChartsLayerContainer-root")!.getAttribute("aria-label")!
    }
  ),
  pies(
    "PieSeries.data",
    "pie-whole",
    `series={[{ data: [{ value: 10, label: "All" }] }]}`
  ),
  radars(
    "RadarChart",
    "radar",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5], label: "One" }, { data: [1, 6, 3], label: "Two", fillArea: true }]}`
  ),
  radars(
    "RadarChart.width",
    "radar-size",
    `width={333} height={210} radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5] }]}`
  ),
  radars(
    "RadarChart.margin",
    "radar-margin",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5] }]} margin={{ left: 20, top: 10 }}`
  ),
  radars(
    "RadarChart.divisions",
    "radar-divisions",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5] }]} divisions={3}`
  ),
  radars(
    "RadarChart.shape",
    "radar-circular",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5] }]} shape="circular"`
  ),
  radars(
    "RadarChart.stripeColor",
    "radar-stripes-none",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5] }]} stripeColor={null}`
  ),
  radars(
    "RadarChart.stripeColor",
    "radar-stripes-own",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5] }]} stripeColor={(index) => index === 1 ? "#ddeeff" : "none"}`
  ),
  radars(
    "RadarChart.radar",
    "radar-metrics",
    `radar={{ metrics: [{ name: "A", min: 2, max: 6 }, { name: "B", max: 4 }, "C"] }} series={[{ data: [4, 3, 5] }]}`
  ),
  radars(
    "RadarChart.radar",
    "radar-start-angle",
    `radar={{ metrics: ["A", "B", "C"], startAngle: 90, labelGap: 20 }} series={[{ data: [4, 3, 5] }]}`
  ),
  radars(
    "RadarChart.radar",
    "radar-labels",
    `radar={{ metrics: ["Alpha", "Beta"], labelFormatter: (name) => name[0] }} series={[{ data: [4, 3] }]}`
  ),
  radars(
    "RadarChart.radar",
    "radar-max",
    `radar={{ metrics: ["A", "B", "C"], max: 10 }} series={[{ data: [4, 3, 5] }, { data: [8, 2, 6] }]}`
  ),
  radars(
    "RadarChart.colors",
    "radar-colors",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5] }, { data: [1, 6, 3] }]} colors={["#112233", "#445566"]}`
  ),
  radars(
    "RadarChart.hideLegend",
    "radar-legend",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5], label: "One" }, { data: [1, 6, 3], label: "Two" }]}`,
    { read: legend }
  ),
  radars(
    "RadarChart.hideLegend",
    "radar-legend-hidden",
    `hideLegend radar={{ metrics: ["A", "B"] }} series={[{ data: [4, 3], label: "One" }]}`,
    { read: legend }
  ),
  radars(
    "RadarChart.title",
    "radar-title",
    `title="Sales" radar={{ metrics: ["A", "B"] }} series={[{ data: [4, 3] }]}`,
    {
      read: (node) =>
        node.querySelector(".MuiChartsLayerContainer-root")!.getAttribute("aria-label")!
    }
  ),
  radars(
    "RadarChart.className",
    "radar-class-name",
    `className="mine" radar={{ metrics: ["A", "B"] }} series={[{ data: [4, 3] }]}`,
    {
      read: (node) => String(!!node.querySelector(".mine"))
    }
  ),
  radars(
    "RadarSeries.data",
    "radar-one-metric",
    `radar={{ metrics: ["A"] }} series={[{ data: [4] }]}`
  ),
  radars(
    "RadarSeries.fillArea",
    "radar-fill",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5], fillArea: true }, { data: [1, 6, 3], fillArea: false }]}`
  ),
  radars(
    "RadarSeries.hideMark",
    "radar-no-marks",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5], hideMark: true }]}`
  ),
  radars(
    "RadarSeries.color",
    "radar-color",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ data: [4, 3, 5], color: "#abcdef" }, { data: [1, 6, 3] }]}`
  ),
  radars(
    "RadarSeries.label",
    "radar-label-function",
    `radar={{ metrics: ["A", "B"] }} series={[{ data: [4, 3], label: (place) => "In " + place }]}`,
    { read: legend }
  ),
  radars(
    "RadarSeries.id",
    "radar-series-id",
    `radar={{ metrics: ["A", "B"] }} series={[{ data: [4, 3], id: "mine", label: "First" }]}`,
    { read: legend }
  ),
  radars(
    "RadarSeries.type",
    "radar-series-type",
    `radar={{ metrics: ["A", "B", "C"] }} series={[{ type: "radar", data: [4, 3, 5] }]}`
  )
];
