import { print } from "ziran";
import {
  createComposition,
  composeView,
  disposeComposition,
  emitMaterial
} from "ziran/ui/composition";
import photo from "../../zx-image/view-three/quarters.webp";

export function main() {
  const root = createComposition(
    (scope) => {
      emitMaterial(scope, "background", "image", {
        painter: photo,
        contentDescription: null,
        modifier: "position:absolute;width:100%;height:100%",
        alignment: "center-end",
        contentScale: "crop"
      });
      emitMaterial(scope, "photo", "image", {
        painter: photo,
        contentDescription: "Four quadrants"
      });
    },
    () => {}
  );
  const nodes = composeView(root)();
  const back = nodes[0].props,
    front = nodes[1].props;
  if (
    nodes[0].tag !== "img" ||
    back.src !== photo ||
    back.alt !== "" ||
    back["aria-hidden"] !== "true" ||
    !back.style.includes(
      "object-fit:cover;object-position:right center;position:absolute"
    ) ||
    front.src !== photo ||
    front.alt !== "Four quadrants" ||
    front["aria-hidden"] ||
    !front.style.includes("object-fit:contain;object-position:center center")
  )
    throw new Error(JSON.stringify(nodes));
  disposeComposition(root);
  print("Bundled images passed");
}
