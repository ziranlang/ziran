import type { Case } from "./case.ts";

/* Styles that React Native writes as objects or in its own words. Both sides give them as
 * the same facts, from what they hand to their host.
 * tests/ui/react_looks.py looks at them in a window. */
export type Look =
  | "shadow"
  | "raised"
  | "image"
  | "size"
  | "position"
  | "repeat"
  | "origin"
  | "textShadow"
  | "place"
  | "selects"
  | "tint"
  | "cursor"
  | "way"
  | "line"
  | "dashes"
  | "ground"
  | "under"
  | "filter"
  | "blend"
  | "isolated"
  | "back"
  | "even"
  | "links";
/** The facts of LOOK for the view named "own" of ELEMENT. */
export type ReadLook = (element: any, look: Look) => Promise<any>;

const red = "#ff0000",
  blue = "#0000ff";
const stops = [
  { color: red, positions: ["0%"] },
  { color: "rgba(0, 0, 255, 0.5)", positions: ["80%"] }
];
const grounds: Record<string, [Look, any[]]> = {
  backgroundImage: [
    "image",
    [
      "linear-gradient(90deg, #ff0000 10%, #0000ff 60%)",
      [{ type: "linear-gradient", direction: "to right", colorStops: stops }],
      [{ type: "linear-gradient", colorStops: stops }]
    ]
  ],
  backgroundSize: ["size", ["20px 30px", [{ x: 12, y: "50%" }], [{ x: 9, y: "auto" }]]],
  backgroundPosition: ["position", ["left 4px top 6px", [{ left: "10%", top: 5 }]]],
  backgroundRepeat: ["repeat", ["no-repeat repeat", [{ x: "repeat", y: "no-repeat" }]]]
};
const effects: any[] = [
  "Blur(5px) hue-rotate(1.5rad) opacity(40%) saturate(2)",
  "drop-shadow(2px 3px 4px #ff0000) sepia(0.5)",
  "drop-shadow(rgba(0, 0, 255, 0.5) 0 5px)",
  "drop-shadow(2 3px)",
  "blur(5%) invert(1)",
  "none",
  [{ brightness: 1.5 }, { contrast: "50%" }, { grayscale: "0.25" }, { invert: 1 }],
  [{ blur: 3 }, { hueRotate: "-90deg" }, { hueRotate: 0 }],
  [{ dropShadow: "1px 2px" }, { opacity: 0.5 }],
  [{ dropShadow: { offsetX: -2, offsetY: "6px", standardDeviation: 3, color: red } }],
  [{ dropShadow: { offsetX: 1, offsetY: 2 } }],
  [{ brightness: 2 }, { hueRotate: 90 }],
  [{ sepia: -1 }]
];
const modes = (
  "normal multiply screen overlay darken lighten color-dodge color-burn hard-light " +
  "soft-light difference exclusion hue saturation color luminosity"
).split(" ");
const turns = [
  undefined,
  [{ rotateY: "180deg" }],
  [{ rotateX: "100deg" }],
  [{ rotateX: "80deg" }, { scale: 2 }],
  [{ rotateY: "3rad" }],
  [{ rotate: "180deg" }]
];
const shared: Record<string, [Look, any[], any?]> = {
  filter: ["filter", effects],
  mixBlendMode: ["blend", modes],
  isolation: ["isolated", ["isolate", "auto"]],
  cursor: ["cursor", ["pointer", "auto"]],
  boxShadow: [
    "shadow",
    [
      "2px 3px 4px 1px #ff0000",
      [{ offsetX: 2, offsetY: "3px", blurRadius: 4, spreadDistance: 1, color: red }],
      [
        { offsetX: -1, offsetY: 5, inset: true },
        { offsetX: 0, offsetY: 7, color: blue }
      ]
    ]
  ],
  elevation: ["raised", [6, 0], { backgroundColor: "white" }],
  shadowColor: ["raised", [red], { backgroundColor: "white", elevation: 8 }],
  transformOrigin: ["origin", ["10px 20%", [4, "25%", 0]]],
  ...grounds,
  ...Object.fromEntries(
    Object.entries(grounds).map(([name, value]) => [`experimental_${name}`, value])
  )
};
const styles: Record<string, Record<string, [Look, any[], any?]>> = {
  View: {
    ...shared,
    backfaceVisibility: [
      "back",
      turns.flatMap((transform) =>
        ["hidden", "visible"].map((backfaceVisibility) => ({
          backfaceVisibility,
          transform,
          opacity: 0.5
        }))
      )
    ]
  },
  Text: {
    ...shared,
    textShadowColor: ["textShadow", [red], { textShadowRadius: 3 }],
    textShadowOffset: [
      "textShadow",
      [{ width: 2, height: 5 }],
      { textShadowColor: blue }
    ],
    textShadowRadius: ["textShadow", [4], { textShadowColor: blue }],
    textAlignVertical: ["place", ["top", "center", "bottom"]],
    verticalAlign: ["place", ["top", "middle", "bottom"]],
    writingDirection: ["way", ["rtl", "ltr", "auto"]],
    textDecorationColor: ["line", [red, "rgba(0, 0, 255, 0.5)"]],
    textDecorationStyle: ["dashes", ["solid", "double", "dotted", "dashed", "wavy"]],
    userSelect: ["selects", ["text", "none", "auto"]]
  },
  Image: { ...shared, tintColor: ["tint", [red, "rgba(0, 0, 255, 0.5)"]] }
};
/** A color of the phone by name, alone and with others. */
const phoneColors = (R: any): any[] => {
  const name = (color: string) => `@android:color/${color}`;
  return [
    R.PlatformColor(name("holo_blue_dark")),
    R.PlatformColor(name("nowhere"), name("white"), name("black")),
    R.PlatformColor(name("nowhere"), { fallback: "rgba(255, 0, 0, 0.5)" }),
    R.PlatformColor(name("darker_gray"), { fallback: "blue" }),
    R.PlatformColor("white", { fallback: "blue" }),
    R.PlatformColor(name("nowhere"))
  ];
};
const fields = ["blurRadius", "color", "inset", "offsetX", "offsetY", "spreadDistance"];

/** What Android's Linkify finds in the text above, by the kinds of dataDetectorType. */
export const found: Record<string, string> = {
  link: "www.example.com",
  email: "a@example.org",
  phoneNumber: "+1 555 010 9999"
};
const filterNames = [
  "FilterFunction",
  ...["", ".color", ".offsetX", ".offsetY", ".standardDeviation"].map(
    (field) => `DropShadowValue${field}`
  )
];

export function lookCases(R: any, create: any, read: ReadLook): Case[] {
  const view = (props: any, name = "View") =>
    create(R[name], { nativeID: "own", ...props });
  return [
    {
      id: "PlatformColor is the first color that the phone knows",
      covers: ["PlatformColor", "NativeColorValue", "OpaqueColorValue"],
      run: async () => {
        const seen: any[] = [];
        for (const backgroundColor of phoneColors(R)) {
          seen.push(await read(view({ style: { backgroundColor } }), "ground"));
        }
        return seen;
      }
    },
    {
      id: "TextInput draws a line under its text",
      covers: ["TextInputProps", "TextInputAndroidProps"].map(
        (name) => `${name}.underlineColorAndroid`
      ),
      run: async () => {
        const seen: any[] = [];
        for (const color of [undefined, "red", "rgba(0, 0, 255, 0.5)"]) {
          const element = view({ underlineColorAndroid: color }, "TextInput");
          seen.push(await read(element, "under"));
        }
        return seen;
      }
    },
    ...["Text", "TextInput"].map((name) => ({
      id: `${name} breaks its lines evenly`,
      covers: (name === "Text"
        ? ["TextProps", "unstable_NativeTextProps"]
        : ["TextInputProps", "TextInputAndroidProps"]
      ).map((owner) => `${owner}.textBreakStrategy`),
      run: async () => {
        const seen: any[] = [];
        for (const textBreakStrategy of [
          undefined,
          "simple",
          "highQuality",
          "balanced"
        ]) {
          const props = { nativeID: "own", multiline: true, textBreakStrategy };
          const child = name === "Text" ? "some words" : null;
          seen.push(await read(create(R[name], props, child), "even"));
        }
        return seen;
      }
    })),
    {
      id: "Text finds addresses",
      covers: ["TextProps", "unstable_NativeTextProps"].map(
        (owner) => `${owner}.dataDetectorType`
      ),
      run: async () => {
        const seen: any[] = [];
        for (const dataDetectorType of [
          undefined,
          "none",
          "link",
          "email",
          "phoneNumber",
          "all"
        ]) {
          const text = `See ${found.link}, ${found.email} or ${found.phoneNumber}.`;
          const props = { nativeID: "own", dataDetectorType };
          seen.push(await read(create(R.Text, props, text), "links"));
        }
        return seen;
      }
    },
    ...Object.entries(styles).flatMap(([name, properties]) =>
      Object.entries(properties).map(([property, [look, values, base]]) => ({
        id: `${name} look ${property}`,
        covers: [
          `${name}Style.${property}`,
          ...(name === "View" && property === "boxShadow"
            ? fields.map((field) => `BoxShadowValue.${field}`)
            : []),
          ...(name === "View" && property === "filter" ? filterNames : [])
        ],
        run: async () => {
          const seen: any[] = [];
          for (const value of values) {
            const props: any = {
              nativeID: "own",
              style: look === "back" ? value : { ...base, [property]: value }
            };
            if (name === "Image") {
              props.source = { uri: "a.png" };
            }
            const child = name === "Text" ? "words" : null;
            seen.push(await read(create(R[name], props, child), look));
          }
          return seen;
        }
      }))
    )
  ];
}
