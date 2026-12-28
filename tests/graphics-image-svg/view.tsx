import { print } from "ziran";
import type { ImageHandle } from "ziran";
import {
  appendRecordImage,
  beginImage,
  cancelImage,
  finishImage,
  pollImage
} from "ziran/graphics/image";
import { architecture, nonSvgXml, plainText } from "./fixture";
import "./view.css";

function require(condition: boolean, message: string) {
  if (!condition) {
    throw new Error(message);
  }
}

function begin(record: any, hash: string): ImageHandle {
  const image = beginImage("image/svg+xml", record.size, hash, "record");
  if (image === undefined) {
    throw new Error("SVG MIME must be accepted at begin");
  }
  return image;
}

function reject(record: any, hash: string, label: string) {
  const image = begin(record, hash);
  require(pollImage(image) === "pending", label + ": starts pending");
  require(appendRecordImage(image, record.hex), label + ": record append");
  require(!finishImage(image), label + ": rejected at finish");
  require(pollImage(image) === "failed", label + ": remains failed");
  cancelImage(image);
}

reject(architecture, "0".repeat(64), "SHA mismatch");
reject(plainText, plainText.sha256, "Plain text");
reject(nonSvgXml, nonSvgXml.sha256, "Non-SVG XML root");
require(beginImage("text/plain", plainText.size, plainText.sha256, "record") ===
  undefined, "text/plain is not an accepted image media type");
const thumbnails: ImageHandle[] = [];
for (let i = 0; i < 128; i++) {
  const thumbnail = beginImage(
    "image/svg+xml",
    architecture.size,
    architecture.sha256,
    "record",
    64
  );
  if (!thumbnail) {
    throw new Error("thumbnail slot missing");
  }
  thumbnails.push(thumbnail);
}
const originals: ImageHandle[] = [];
for (let i = 0; i < 7; i++) {
  const original = begin(architecture, architecture.sha256);
  require(appendRecordImage(
    original,
    architecture.hex
  ), "concurrent original record append");
  require(finishImage(original), "concurrent original record authentication");
  originals.push(original);
}
require(beginImage(
  "image/svg+xml",
  architecture.size,
  architecture.sha256,
  "record"
) === undefined, "seven-handle pool bound remains enforced");
require(!beginImage(
  "image/svg+xml",
  architecture.size,
  architecture.sha256,
  "record",
  64
), "thumbnail pool bound");
for (const thumbnail of thumbnails) {
  cancelImage(thumbnail);
}
require(!beginImage(
  "image/svg+xml",
  architecture.size,
  architecture.sha256,
  "record",
  129
), "large thumbnail uses general slots");
require(!beginImage(
  "image/svg+xml",
  131073,
  architecture.sha256,
  "record",
  64
), "large file uses general slots");
for (const original of originals) {
  cancelImage(original);
}
print("PASS seven concurrent originals, pool bound and released slots");
const image = begin(architecture, architecture.sha256);
require(image.mime === "image/svg+xml", "handle retains the declared SVG MIME");
require(pollImage(image) === "pending", "valid handle starts pending");
require(appendRecordImage(image, architecture.hex), "canonical SVG record append");
require(finishImage(image), "canonical SVG SHA and signature accepted at finish");
require(pollImage(image) ===
  "pending", "finish alone does not claim decoder readiness");
print("PASS SVG record authentication and rejection cases");

let decoded = false;

function frame() {
  if (decoded) {
    return false;
  }
  const status = pollImage(image);
  require(status !== "failed", "canonical SVG actual platform decoder failed");
  if (status === "ready") {
    decoded = true;
    print("PASS SVG actual platform decoder ready");
    return true;
  }
  return false;
}

export default (
  <window title="Graphics SVG image regression" w={600} h={360} bg="#ffffff">
    <main onFrame={frame}>
      <p>Authenticated SVG image</p>
      <img id="architecture" src={image} alt="One ZX image, three ways to run it" />
    </main>
  </window>
);
