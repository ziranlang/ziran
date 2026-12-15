import { Raylib } from "../../modules/raylib/raylib.c";

export function sample(step: number) {
  return Raylib.ColorLerpRGBA(0x153967ff, 0x64efbaff, step / 8.0);
}
