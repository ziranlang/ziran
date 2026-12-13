import { print } from "ziran";

function draw(width: number) {
  const canvas = document.createElement("canvas");
  canvas.width = width;
  canvas.height = 80;
  const ctx = canvas.getContext("2d")!;
  ctx.fillStyle = "#0000ff";
  ctx.fillRect(0, 0, width, 80);
  ctx.save();
  ctx.translate(width / 2, 40);
  ctx.rotate(Math.PI / 2);
  ctx.scale(2, 1);
  ctx.beginPath();
  ctx.rect(-10, -30, 20, 60);
  ctx.clip();
  ctx.fillStyle = "#ff0000";
  ctx.fillRect(-20, -60, 40, 120);
  ctx.restore();
  ctx.globalAlpha = 0.5;
  ctx.fillStyle = "#00ff00";
  ctx.fillRect(8, 8, 16, 16);
  ctx.clearRect(12, 12, 8, 8);
  ctx.globalAlpha = 1;
  ctx.fillStyle = "#ff8800";
  ctx.beginPath();
  ctx.rect(width - 64, 8, 56, 56);
  ctx.rect(width - 48, 24, 24, 24);
  ctx.fill("evenodd");

  // Raw scan lines only. All geometry and expected colors live in the runner.
  print(ctx.getImageData(0, 40, width, 1).data.join(","));
  print(ctx.getImageData(width / 2, 0, 1, 80).data.join(","));
  print(ctx.getImageData(0, 16, 32, 1).data.join(","));
}

export function main() {
  draw(360);
  draw(1080);
}
