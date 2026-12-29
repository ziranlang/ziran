import { controlTree } from "./accessibility.ts";
import type { Case } from "./case.ts";

const images = ["Image", "ImageBackground"];
const variants = [
  { alt: "Portrait", style: { resizeMode: "contain" } },
  { alt: "Landscape", style: { resizeMode: "stretch" } },
  {
    alt: "Portrait",
    accessibilityLabel: "Frame",
    resizeMode: "stretch",
    style: { resizeMode: "cover" }
  },
  {
    alt: "Portrait",
    accessibilityLabel: "Frame",
    "aria-label": "Gallery",
    resizeMode: "contain",
    style: { resizeMode: "cover" }
  },
  { resizeMode: "cover", style: { objectFit: "scale-down" } },
  { resizeMode: "cover", style: { objectFit: "fill" } }
];
export const pictureItems = images.flatMap((name, index) =>
  variants.map((variant, i) => ({
    name,
    variant,
    id: `fit-${name}-${i}`,
    tag: 17001 + index * 100 + i * 10
  }))
);

export function pictureTree(R: any, create: any, item: (typeof pictureItems)[number]) {
  const { name, variant, id } = item;
  const { style, ...props } = variant;
  return controlTree(R, create, name, {
    ...props,
    accessible: false,
    testID: id,
    [name === "Image" ? "style" : "imageStyle"]: [
      { resizeMode: "cover" },
      [false, style]
    ]
  });
}

export function pictureCases(
  read: (item: (typeof pictureItems)[number]) => any
): Case[] {
  return images.flatMap((name) => {
    const items = pictureItems.filter((p) => p.name === name);
    return [
      {
        id: `${name} alt and explicit labels`,
        covers: [`${name}Props.alt`, "ImagePropsBase.alt"],
        run: () =>
          items.map((item) => {
            const props = read(item);
            return [props.accessible, props.accessibilityLabel ?? null];
          })
      },
      {
        id: `${name} resize precedence`,
        covers: [
          `${name}Props.resizeMode`,
          "ImagePropsBase.resizeMode",
          "ImageStyle.resizeMode",
          "ImageStyle.objectFit"
        ],
        run: () =>
          items.map((item) => {
            const mode = read(item).resizeMode;
            if (!mode) {
              throw Error(`No mode for ${item.id}`);
            }
            return mode;
          })
      }
    ];
  });
}
