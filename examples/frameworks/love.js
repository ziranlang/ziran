import { graphics, open, run, window } from "../../modules/love/love";

let angle = 0;
let speed = 1;

export function main() {
  const love = open();
  love.load = () => {
    window.setMode(720, 360);
    graphics.setBackgroundColor(0.05, 0.08, 0.18);
  };
  love.mousepressed = () => {
    speed = -speed;
  };
  love.update = (dt) => {
    angle += dt * speed;
  };
  love.draw = () => {
    graphics.setColor(1, 0.75, 0.26);
    graphics.circle("fill", 360, 180, 32);
    for (let i = 1; i <= 3; i++) {
      const radius = 30 + i * 40;
      const phase = (angle * 2) / i + i * 2;
      graphics.setColor(0.2, 0.31, 0.47);
      graphics.circle("line", 360, 180, radius);
      graphics.setColor(0.2 * i, 0.95, 1);
      graphics.circle(
        "fill",
        360 + radius * Math.cos(phase),
        180 + radius * Math.sin(phase),
        5 + i * 3
      );
    }
  };
  run();
}
