import type { Look, ReadLook } from "../looks.ts";
import { nodes, show } from "./lists.ts";

const color = (value: any) => (value ?? 0xff000000) >>> 0;
const place: Record<string, string> = { top: "start", center: "center", bottom: "end" };

/* What the props of a view say in the terms of looks.ts. */
const facts: Record<Look, (props: any) => any> = {
  shadow: ({ boxShadow }) =>
    boxShadow.map((shadow: any) => ({
      x: shadow.offsetX,
      y: shadow.offsetY,
      blur: shadow.blurRadius ?? 0,
      spread: shadow.spreadDistance ?? 0,
      color: color(shadow.color),
      inset: !!shadow.inset
    })),
  raised: ({ elevation, shadowColor }) =>
    elevation ? [elevation, color(shadowColor) % 0x1000000] : null,
  image: (props) =>
    (props.backgroundImage ?? props.experimental_backgroundImage).map((image: any) => ({
      type: image.type,
      angle: image.direction.value,
      stops: image.colorStops.map((stop: any) => [color(stop.color), stop.position])
    })),
  size: (props) =>
    (props.backgroundSize ?? props.experimental_backgroundSize).map(({ x, y }: any) => [
      x,
      y
    ]),
  position: (props) =>
    (props.backgroundPosition ?? props.experimental_backgroundPosition).map(
      ({ left, top }: any) => [left, top]
    ),
  repeat: (props) =>
    (props.backgroundRepeat ?? props.experimental_backgroundRepeat).map(
      ({ x, y }: any) => [x, y]
    ),
  origin: ({ transformOrigin }) => transformOrigin.slice(0, 2),
  textShadow: ({ textShadowOffset, textShadowRadius, textShadowColor }) => [
    textShadowOffset?.width ?? 0,
    textShadowOffset?.height ?? 0,
    textShadowRadius ?? 0,
    color(textShadowColor)
  ],
  place: ({ textAlignVertical }) => place[textAlignVertical],
  selects: ({ selectable }) => !!selectable,
  tint: ({ tintColor }) => color(tintColor),
  cursor: ({ cursor }) => cursor,
  way: ({ writingDirection }) => writingDirection ?? "auto",
  line: ({ textDecorationColor }) => color(textDecorationColor)
};

export const readLook: ReadLook = async (element, look) => {
  const page = nodes(await show(element));
  return facts[look](page.find((node) => node.props.nativeID === "own").props);
};
