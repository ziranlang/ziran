import font from "../../modules/paint/assets/LiberationMono-Regular.ttf";
import flower from "../account-forms/flower.png";

export function printInputs() {
  return {
    font,
    pages: [{ picture: flower, caption: "A flower in the garden" }],
    layout: { paper: "A4", landscape: false, booklet: false, staples: false }
  };
}
