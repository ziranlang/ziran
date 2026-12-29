import { pictureTree, pictureItems } from "./pictures.ts";
import { resolve } from "./event-host.ts";

export function pictureHost(R: any, create: any, render: any) {
  return (item: (typeof pictureItems)[number]) => {
    const { id, tag: rootTag } = item;
    R.AppRegistry.registerComponent(id, () => () => pictureTree(R, create, item));
    R.AppRegistry.runApplication(id, { rootTag });
    try {
      const props = resolve(render(rootTag), id);
      const fit = props.style
        .split(";")
        .map((s: string) => s.trim())
        .find((s: string) => s.startsWith("object-fit:"))
        ?.split(":")[1]
        .trim();
      return {
        accessible: props.accessible === true,
        accessibilityLabel: props["aria-label"],
        resizeMode: fit === "fill" ? "stretch" : fit
      };
    } finally {
      R.AppRegistry.unmountApplicationComponentAtRootTag(rootTag);
    }
  };
}
