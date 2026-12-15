// The raylib and raygui palette examples expose the same step-to-RGBA callback.
// Keep each language's actual export shape when checking their TSX views.
declare module "*/sample.c" {
  export function sample(step: number): number;
}
declare module "*/sample.py" {
  export function sample(step: number): number;
}
declare module "*/sample.lua" {
  export default function sample(step: number): number;
}
declare module "*/Sample.java" {
  export class Sample {
    static sample(step: number): number;
  }
}
declare module "*/raylib/raylib.c" {
  export const Raylib: typeof import("../../modules/raylib/raylib").Raylib;
}
declare module "*/raylib/raygui.c" {
  export const Raygui: typeof import("../../modules/raylib/raygui").Raygui;
}
