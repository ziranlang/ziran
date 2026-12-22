import { event, filesystem, graphics, math, open, run, window } from "ziran/love/love";

const love = open();
let frames = 0;

love.keypressed = (key, _scancode, isrepeat) => console.log("key", key, isrepeat);
love.update = () => {
  frames++;
  if (frames === 2) {
    window.setTitle("Game");
    console.log("title", window.getTitle());
    filesystem.setIdentity("ziran-love-languages");
    filesystem.write("note.txt", "saved");
    console.log("file", filesystem.read("note.txt")[0]);
    math.setRandomSeed(7);
    const roll = math.random(6);
    console.log("random", roll >= 1 && roll <= 6);
    event.push("keypressed", "b", "b", false);
  }
  if (frames === 5) {
    event.quit();
  }
};
love.draw = () => {
  if (frames !== 2) {
    return;
  }
  const canvas = graphics.newCanvas(32, 32);
  graphics.setCanvas(canvas);
  graphics.setColor(1, 0, 0);
  graphics.polygon("fill", [0, 0, 32, 0, 32, 32, 0, 32]);
  graphics.setColor(0, 0, 1);
  graphics.ellipse("fill", 16, 16, 8, 8);
  graphics.setCanvas();
  const pixels = canvas.newImageData();
  const corner = pixels.getPixel(2, 2);
  console.log("corner", corner[0], corner[2]);
  const middle = pixels.getPixel(16, 16);
  console.log("middle", middle[0], middle[2]);
};
run();
