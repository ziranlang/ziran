import type { Resource } from "ziran";
import ui from "./assets/ui.webp";

export interface IconDefinition {
  id: number;
  name: string;
  image: Resource;
  x: number;
  y: number;
  width: number;
  height: number;
}

// Stable IDs and crops from the original Kryon sheet manifests.
export const icons: IconDefinition[] = [
  { id: 1, name: "activity", image: ui, x: 0, y: 0, width: 64, height: 64 },
  { id: 2, name: "amen", image: ui, x: 64, y: 0, width: 64, height: 64 },
  { id: 3, name: "backward", image: ui, x: 128, y: 0, width: 64, height: 64 },
  { id: 4, name: "c", image: ui, x: 192, y: 0, width: 64, height: 64 },
  { id: 5, name: "calendar", image: ui, x: 256, y: 0, width: 64, height: 64 },
  { id: 6, name: "check", image: ui, x: 320, y: 0, width: 64, height: 64 },
  { id: 7, name: "edit", image: ui, x: 384, y: 0, width: 64, height: 64 },
  { id: 8, name: "eye", image: ui, x: 448, y: 0, width: 64, height: 64 },
  { id: 9, name: "eye_off", image: ui, x: 0, y: 64, width: 64, height: 64 },
  { id: 10, name: "fingerprint", image: ui, x: 64, y: 64, width: 64, height: 64 },
  { id: 11, name: "forward", image: ui, x: 128, y: 64, width: 64, height: 64 },
  { id: 12, name: "gear", image: ui, x: 192, y: 64, width: 64, height: 64 },
  { id: 13, name: "globe", image: ui, x: 256, y: 64, width: 64, height: 64 },
  { id: 14, name: "home", image: ui, x: 320, y: 64, width: 64, height: 64 },
  { id: 15, name: "jupiter", image: ui, x: 384, y: 64, width: 64, height: 64 },
  { id: 21, name: "left", image: ui, x: 448, y: 64, width: 64, height: 64 },
  { id: 22, name: "lightoff", image: ui, x: 0, y: 128, width: 64, height: 64 },
  { id: 23, name: "lighton", image: ui, x: 64, y: 128, width: 64, height: 64 },
  { id: 24, name: "link", image: ui, x: 128, y: 128, width: 64, height: 64 },
  { id: 25, name: "manual", image: ui, x: 192, y: 128, width: 64, height: 64 },
  { id: 26, name: "mars", image: ui, x: 256, y: 128, width: 64, height: 64 },
  { id: 27, name: "mercury", image: ui, x: 320, y: 128, width: 64, height: 64 },
  { id: 28, name: "moon", image: ui, x: 384, y: 128, width: 64, height: 64 },
  { id: 29, name: "music", image: ui, x: 448, y: 128, width: 64, height: 64 },
  { id: 30, name: "mute", image: ui, x: 0, y: 192, width: 64, height: 64 },
  { id: 31, name: "nav_habits", image: ui, x: 128, y: 448, width: 64, height: 64 },
  { id: 32, name: "nav_list", image: ui, x: 64, y: 448, width: 64, height: 64 },
  { id: 33, name: "nav_practice", image: ui, x: 192, y: 448, width: 64, height: 64 },
  { id: 34, name: "nav_settings", image: ui, x: 256, y: 448, width: 64, height: 64 },
  { id: 35, name: "pause", image: ui, x: 64, y: 192, width: 64, height: 64 },
  { id: 39, name: "pencil", image: ui, x: 128, y: 192, width: 64, height: 64 },
  { id: 40, name: "pet", image: ui, x: 192, y: 192, width: 64, height: 64 },
  { id: 89, name: "play", image: ui, x: 256, y: 192, width: 64, height: 64 },
  { id: 90, name: "plus", image: ui, x: 320, y: 192, width: 64, height: 64 },
  { id: 91, name: "profile", image: ui, x: 384, y: 192, width: 64, height: 64 },
  { id: 94, name: "return", image: ui, x: 448, y: 192, width: 64, height: 64 },
  { id: 95, name: "right", image: ui, x: 0, y: 256, width: 64, height: 64 },
  { id: 96, name: "rocket", image: ui, x: 64, y: 256, width: 64, height: 64 },
  { id: 97, name: "routine", image: ui, x: 128, y: 256, width: 64, height: 64 },
  { id: 98, name: "saturn", image: ui, x: 192, y: 256, width: 64, height: 64 },
  { id: 99, name: "save", image: ui, x: 256, y: 256, width: 64, height: 64 },
  { id: 100, name: "sound", image: ui, x: 320, y: 256, width: 64, height: 64 },
  { id: 101, name: "sound0", image: ui, x: 384, y: 256, width: 64, height: 64 },
  { id: 102, name: "sound1", image: ui, x: 448, y: 256, width: 64, height: 64 },
  { id: 103, name: "sound2", image: ui, x: 0, y: 320, width: 64, height: 64 },
  { id: 104, name: "sound3", image: ui, x: 64, y: 320, width: 64, height: 64 },
  { id: 105, name: "stack", image: ui, x: 128, y: 320, width: 64, height: 64 },
  { id: 106, name: "stat", image: ui, x: 192, y: 320, width: 64, height: 64 },
  { id: 107, name: "sun", image: ui, x: 256, y: 320, width: 64, height: 64 },
  { id: 108, name: "text", image: ui, x: 320, y: 320, width: 64, height: 64 },
  { id: 113, name: "timeline", image: ui, x: 384, y: 320, width: 64, height: 64 },
  { id: 114, name: "todos", image: ui, x: 448, y: 320, width: 64, height: 64 },
  { id: 115, name: "trash", image: ui, x: 0, y: 384, width: 64, height: 64 },
  { id: 116, name: "venus", image: ui, x: 64, y: 384, width: 64, height: 64 },
  { id: 117, name: "warning", image: ui, x: 0, y: 448, width: 64, height: 64 },
  { id: 118, name: "weekly", image: ui, x: 128, y: 384, width: 64, height: 64 },
  {
    id: 119,
    name: "workbook/clear_formatting",
    image: ui,
    x: 192,
    y: 384,
    width: 64,
    height: 64
  },
  {
    id: 120,
    name: "workbook/fill_color",
    image: ui,
    x: 256,
    y: 384,
    width: 64,
    height: 64
  },
  {
    id: 121,
    name: "workbook/text_color",
    image: ui,
    x: 320,
    y: 384,
    width: 64,
    height: 64
  },
  { id: 122, name: "wrench", image: ui, x: 384, y: 384, width: 64, height: 64 },
  { id: 123, name: "x", image: ui, x: 448, y: 384, width: 64, height: 64 },
  { id: 127, name: "expand", image: ui, x: 320, y: 448, width: 64, height: 64 }
];

export function icon(id: number): IconDefinition | undefined {
  for (let i = 0; i < icons.length; i++) {
    if (icons[i].id === id) {
      return icons[i];
    }
  }
  return undefined;
}

export function iconNamed(name: string): IconDefinition | undefined {
  for (let i = 0; i < icons.length; i++) {
    if (icons[i].name === name) {
      return icons[i];
    }
  }
  return undefined;
}
