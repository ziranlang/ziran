// Platform appearance data, independent of a renderer, app or Material theme.
export interface SystemColors {
  window: string;
  text: string;
  surface: string;
  surfaceText: string;
  field: string;
  fieldText: string;
  border: string;
  accent: string;
  accentText: string;
  selection: string;
  selectionText: string;
  disabledText: string;
}

export interface SystemTheme {
  source: "gtk" | "android" | "browser";
  name: string;
  mode: "light" | "dark";
  highContrast: boolean;
  reducedMotion: boolean;
  fontFamily: string;
  fontSize: number;
  fontWeight: number;
  colors: SystemColors;
}

export type SystemThemeResult =
  | { state: "ready"; theme: SystemTheme }
  | { state: "error"; error: "unavailable" | "protocol" };
