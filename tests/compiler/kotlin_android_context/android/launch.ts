import { AndroidCurrentActivityService } from "./Launch.kt";
export function main() {
  let dirty = false;
  const screen = AndroidCurrentActivityService(() => {
    dirty = true;
  });
  if (!dirty) throw new Error("Missing initial frame");
  try {
    screen.view();
  } finally {
    screen.destroy();
  }
}
