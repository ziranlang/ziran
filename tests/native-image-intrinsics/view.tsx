import { bounds, print } from "ziran";
import type { ImageHandle } from "ziran";
import {
  beginImage,
  appendRecordImage,
  finishImage,
  pollImage
} from "../../modules/graphics/image";
import { svg, png, webp } from "./assets";
import mark from "../markdown-document-view/images/mark.png";
import "./view.css";

function load(record: any): ImageHandle {
  const image = beginImage(record.mime, record.size, record.sha256, "record");
  if (!image || !appendRecordImage(image, record.hex) || !finishImage(image)) {
    throw new Error("actual source authentication failed");
  }
  return image;
}

const architecture = load(svg),
  social = load(png),
  socialWebp = load(webp);
let step = 0,
  ticks = 0;

function report(): boolean {
  if (++ticks < 4 || step >= 3) {
    return false;
  }
  if (
    pollImage(architecture) !== "ready" ||
    pollImage(social) !== "ready" ||
    pollImage(socialWebp) !== "ready"
  ) {
    return false;
  }
  const ids = [
    "svg",
    "png",
    "webp",
    "natural",
    "height",
    "fixed",
    "aspect",
    "max",
    "flex",
    "live-auto",
    "live-fixed"
  ];
  for (const id of ids) {
    const box = bounds(id);
    if (!box) {
      return false;
    }
    print("BOX " + step + " " + id + " " + box.width + " " + box.height);
  }
  print("STAGE " + step);
  step++;
  ticks = 0;
  return false;
}

function live(): ImageHandle {
  return step === 1 ? social : architecture;
}

export default (
  <window title="Native image intrinsics" w={640} h={1400} bg="#ddccbb">
    <main onFrame={report}>
      <p>
        <img id="svg" src={architecture} width={540} />
      </p>
      <p>
        <img id="png" src={social} style="width:100%;height:auto" />
      </p>
      <p>
        <img id="webp" src={socialWebp} style="width:30%;height:auto" />
      </p>
      <p>
        <img id="natural" src={mark} style="width:auto;height:auto" />
      </p>
      <p>
        <img id="height" src={social} height={63} />
      </p>
      <p>
        <img id="fixed" src={social} width={200} height={50} />
      </p>
      <p>
        <img id="aspect" src={social} style="width:200px;height:auto;aspect-ratio:2" />
      </p>
      <p>
        <img id="max" src={social} style="width:auto;height:auto;max-width:50%" />
      </p>
      <div className="flex">
        <img id="flex" src={mark} style="width:auto;height:auto" />
      </div>
      <p>
        <img id="live-auto" src={architecture} width={270} onFrame={live} />
      </p>
      <p>
        <img
          id="live-fixed"
          src={architecture}
          width={270}
          height={50}
          onFrame={live}
        />
      </p>
    </main>
  </window>
);
