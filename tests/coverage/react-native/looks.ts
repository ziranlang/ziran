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
  | "under";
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
const shared: Record<string, [Look, any[], any?]> = {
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
  View: shared,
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
    ...Object.entries(styles).flatMap(([name, properties]) =>
      Object.entries(properties).map(([property, [look, values, base]]) => ({
        id: `${name} look ${property}`,
        covers: [
          `${name}Style.${property}`,
          ...(name === "View" && property === "boxShadow"
            ? fields.map((field) => `BoxShadowValue.${field}`)
            : [])
        ],
        run: async () => {
          const seen: any[] = [];
          for (const value of values) {
            const props: any = {
              nativeID: "own",
              style: { ...base, [property]: value }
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
