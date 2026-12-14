import type { Rectangle, Vector2 } from "../../modules/gdx/gdx";

export class Catch {
  player: Rectangle;
  drop: Vector2;
  velocity: Vector2;
  score: number;
  missed: number;
  step(): boolean;
  move(x: number): void;
  tick(): void;
}
