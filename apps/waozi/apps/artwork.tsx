import type { Resource } from "ziran";
import habits from "./assets/habits.png";
import practice from "./assets/practice.png";
import diary from "./assets/diary.png";
import lumi from "./assets/lumi.png";

// Use the launcher-size exports. Full-resolution originals belong to their APKs.
export const companionIcons = { habits, practice, diary, lumi };

export function artwork(image: Resource, size: number) {
  return (
    <img
      src={image}
      alt=""
      aria-hidden={true}
      style={
        "width:" +
        size +
        "px;height:" +
        size +
        "px;border-radius:" +
        Math.round(size * 0.27) +
        "px"
      }
    />
  );
}
