import { print, service, signal } from "ziran";
import icon from "./icon.png";

/* tests/ui/pictures.py writes the pictures: 800 by 400 pixels, each of its own color. */
const folder = service("image-folders");
const COUNT = 60;
const places = Array.from({ length: COUNT }, (_, i) => i);
const zoom = signal(1);
const ready = signal(false);
let ticks = 0;

interface Reply {
  state: string;
  image: number;
}

function send(request: Record<string, unknown>): Reply {
  return JSON.parse(folder(JSON.stringify(request)) ?? "{}") as Reply;
}

/* The listing is sorted: the pictures in their order, then the stripes. */
send({ op: "restore", location: "PICTURES" });
const pictures: number[] = [];
for (let i = 0; i <= COUNT; i += 1) {
  pictures.push(send({ op: "image", index: i }).image);
}

function picture(i: number) {
  return { __ziranImage: pictures[i] };
}

/* Every frame asks for a drawing and changes nothing, and the program is too busy to wait
 * for anything: a picture that a worker decodes meanwhile must still be shown. */
function frame(): boolean {
  if (ticks === 0) {
    const states = pictures.map((image) => send({ op: "poll", image }).state);
    if (states.includes("pending")) {
      return true;
    }
  }
  ticks += 1;
  if (ticks === 50) {
    print("read " + pictures.length);
  }
  if (ticks === 60) {
    ready.value = true;
  } else if (ticks === 160) {
    print("settled");
  }
  const end = Date.now() + (ready.value && ticks < 160 ? 20 : 0);
  while (Date.now() < end) {
    /* busy */
  }
  return ticks < 160;
}

export default () => (
  <window title="Pictures" w={420} h={300} bg="#ffffff">
    <main style="position:relative;width:420px;height:300px" onFrame={frame}>
      <div
        id="list"
        style="position:absolute;left:0;top:0;width:210px;height:240px;overflow-y:auto;background:#123456"
      >
        {ready.value &&
          places.map((i) => (
            <img
              key={i}
              src={picture(i)}
              style="display:block;width:200px;height:100px;margin-bottom:4px"
            />
          ))}
      </div>
      <div style="position:absolute;left:220px;top:0;width:200px;height:100px;overflow:hidden">
        {ready.value && (
          <img
            src={picture(COUNT)}
            style={`display:block;width:200px;height:100px;transform-origin:0 0;transform:scale(${zoom.value})`}
          />
        )}
      </div>
      {ready.value && (
        <img
          src={picture(0)}
          style="position:absolute;left:220px;top:110px;width:40px;height:20px"
        />
      )}
      {ready.value && (
        <img
          src={icon}
          imageColor="#ff0000"
          style="position:absolute;left:270px;top:110px;width:20px;height:20px"
        />
      )}
      <div
        style="position:absolute;left:220px;top:250px;width:40px;height:40px;background:#00ff00"
        onClick={() => {
          zoom.value = zoom.value === 1 ? 4 : 1;
        }}
      />
    </main>
  </window>
);
