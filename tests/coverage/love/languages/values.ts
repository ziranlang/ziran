/* Lists and records go to LÖVE as they are; tables come back as ordinary values. */
import {
  data,
  type Data,
  event,
  filesystem,
  graphics,
  math,
  open,
  physics,
  run,
  window
} from "ziran/love/love";

const love = open();
let frames = 0;

function show(name: string, read: () => unknown[]) {
  let text: string;
  try {
    text = read().join(" ");
  } catch (error) {
    text = `error ${error}`;
  }
  console.log(`${name} ${text}`);
}

function values() {
  filesystem.setIdentity("ziran-love-values");
  filesystem.write("note.txt", "x");
  show("window", () => {
    window.setMode(300, 200, { resizable: true, minwidth: 50 });
    const [width, height, settings] = window.getMode();
    return [width, height, settings.resizable, settings.minwidth];
  });
  show("items", () => [filesystem.getDirectoryItems("").includes("note.txt")]);
  show("info", () => {
    const info = filesystem.getInfo("note.txt");
    return [info?.type, info?.size];
  });
  show("data", () => {
    const original: Data = data.newByteData("clone");
    const copy = original.clone();
    original.release();
    return [copy.getString(), copy.getFFIPointer() === undefined];
  });
  show("canvas", () => [graphics.newCanvas(8, 4, { msaa: 0 }).getHeight()]);
  show("color", () => {
    graphics.setColor([1, 0.5, 0]);
    return graphics.getColor();
  });
  show("mesh", () => {
    const corners = [
      [0, 0],
      [1, 0],
      [1, 1]
    ];
    return [graphics.newMesh(corners, "fan").getVertexCount()];
  });
  show("triangles", () => {
    const triangles = math.triangulate([0, 0, 4, 0, 4, 4, 0, 4]);
    return [triangles.length, triangles[0].length];
  });
  show("body", () => {
    const body = physics.newBody(physics.newWorld(0, 9), 0, 0, "dynamic");
    const fixture = physics.newFixture(
      body,
      physics.newPolygonShape([0, 0, 4, 0, 4, 4])
    );
    const list = [1];
    const tag = { health: 1 };
    fixture.setUserData(list);
    body.setUserData(tag);
    return [
      body.getFixtures().length,
      fixture.getUserData() === list,
      body.getUserData() === tag
    ];
  });
}

love.update = () => {
  frames++;
  if (frames === 2) {
    values();
    event.quit();
  }
};
run();
