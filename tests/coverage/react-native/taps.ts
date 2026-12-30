import type { Case } from "./case.ts";

/* A finger in a scroll view while a field has the focus and the keyboard is open. */
export type Tapped = { pressed: boolean; focused: boolean };
/** Tap a button or an empty view of a scroll view with these properties. */
export type Tap = (props: any, on: "button" | "view") => Promise<Tapped>;

const rules: [property: string, rows: any[]][] = [
  [
    "keyboardShouldPersistTaps",
    [
      {},
      { keyboardShouldPersistTaps: "never" },
      { keyboardShouldPersistTaps: "handled" },
      { keyboardShouldPersistTaps: "always" }
    ]
  ],
  [
    "disableScrollViewPanResponder",
    ["never", "handled", "always"].map((keyboardShouldPersistTaps) => ({
      keyboardShouldPersistTaps,
      disableScrollViewPanResponder: true
    }))
  ]
];

export const tapCases = (tap: Tap): Case[] =>
  rules.map(([property, rows]) => ({
    id: `A tap beside a field with ${property}`,
    covers: [`ScrollViewProps.${property}`],
    run: async () => {
      const seen: any[] = [];
      for (const props of rows) {
        const { pressed, focused } = await tap(props, "button");
        seen.push([pressed, focused, (await tap(props, "view")).focused]);
      }
      return seen;
    }
  }));
