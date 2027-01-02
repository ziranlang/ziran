/** The application that libGDX keeps its timers on, for an example without a window. */
import { Gdx } from "ziran/gdx/game";

export function application(): boolean {
  (Gdx as any).app ??= {};
  return true;
}
