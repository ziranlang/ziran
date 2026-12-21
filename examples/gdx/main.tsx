import { signal, viewport } from "ziran";
import type { PointerEvent } from "ziran";
import { Vector2 } from "ziran/gdx/gdx";
import {
  createApplication,
  Gdx,
  FitViewport,
  Texture,
  SpriteBatch
} from "ziran/gdx/game";
import { Catch } from "./Catch.java";
import flower from "../account-forms/flower.png";
import "./garden.css";

let round = new Catch();
const camera = FitViewport(320, 480);
const petals = Texture(flower, 128, 128);
const batch = SpriteBatch(camera);
const pointer = Vector2();
const paused = signal(false);
const score = signal(0);
const misses = signal(0);
const basket = signal("");
let elapsed = 0;

function draw() {
  // The java fields hold the gdx module's dynamic handles; these are the
  // members the layout reads from them each frame.
  const drop = round.drop as { x: number; y: number };
  const player = round.player as {
    x: number;
    y: number;
    width: number;
    height: number;
  };
  batch.begin();
  batch.draw(petals, drop.x - 22, drop.y - 22, 44, 44);
  batch.end();
  const scale = camera.getScreenWidth() / 320;
  const top =
    Gdx.graphics.getHeight() -
    camera.getScreenY() -
    ((player.y + player.height) * camera.getScreenHeight()) / 480;
  basket.value =
    "left:" +
    (camera.getScreenX() + player.x * scale) +
    "px;top:" +
    top +
    "px;width:" +
    player.width * scale +
    "px;height:" +
    player.height * scale +
    "px";
}

const host = createApplication({
  create() {
    elapsed = 0;
  },
  resize(w: number, h: number) {
    camera.update(w, h, true);
  },
  render() {
    if (Gdx.input.isTouched() || Gdx.input.justTouched()) {
      pointer.set(Gdx.input.getX(), Gdx.input.getY());
      round.move(camera.unproject(pointer).x);
    }
    elapsed += Math.min(0.1, Gdx.graphics.getDeltaTime());
    while (elapsed >= 1 / 45) {
      round.tick();
      elapsed -= 1 / 45;
    }
    score.value = round.score;
    misses.value = round.missed;
    draw();
  },
  pause() {
    paused.value = true;
  },
  resume() {
    paused.value = false;
  },
  dispose() {
    batch.dispose();
    petals.dispose();
  }
});

function frame(time: number) {
  const size = viewport();
  if (paused.value || misses.value >= 3) {
    return false;
  }
  return host.frame(time, size.width, size.height);
}

function press(event: PointerEvent) {
  host.pointer(event.clientX, event.clientY, true);
}

function release(event: PointerEvent) {
  host.pointer(event.clientX, event.clientY, false);
}

function toggle() {
  if (misses.value >= 3) {
    round = new Catch();
    score.value = 0;
    misses.value = 0;
    elapsed = 0;
  } else if (paused.value) {
    host.resume();
  } else {
    host.pause();
  }
}

export function closeGame() {
  host.dispose();
  return true;
}

export function Screen() {
  return (
    <main className="garden" onFrame={frame}>
      <div
        className="field"
        onPointerDown={press}
        onPointerMove={(event) => {
          if (Gdx.input.isTouched()) {
            press(event);
          }
        }}
        onPointerUp={release}
        onPointerCancel={release}
      >
        {batch.view()}
        <div className="basket" style={basket.value}>
          <div className="rim" />
        </div>
      </div>
      <div className="hud">
        <div>
          <p className="title">Petal Catch</p>
          <p className="counts">
            {score.value} caught · {3 - misses.value}{" "}
            {misses.value === 2 ? "life" : "lives"}
          </p>
        </div>
        <button onClick={toggle}>
          {misses.value >= 3 ? "Play again" : paused.value ? "Resume" : "Pause"}
        </button>
      </div>
      <p className="hint">
        {misses.value >= 3
          ? "Round over"
          : paused.value
            ? "Paused"
            : "Tap or drag to move the basket"}
      </p>
    </main>
  );
}

export default (
  <window title="Petal Catch" w={400} h={600} bg="#102c29" onCloseRequest={closeGame}>
    <Screen />
  </window>
);
