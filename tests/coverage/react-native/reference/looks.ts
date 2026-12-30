import { found, type Look, type ReadLook } from "../looks.ts";
import { nodes, show } from "./lists.ts";

declare const require: (name: string) => any;
const { processColor } = require("react-native");
const color = (value: any) => (value ?? 0xff000000) >>> 0;
const place: Record<string, string> = { top: "start", center: "center", bottom: "end" };

/* Android's own colors, from the colors.xml of its SDK. */
const phone: Record<string, number> = {
  holo_blue_dark: 0xff0099cc,
  white: 0xffffffff,
  black: 0xff000000,
  darker_gray: 0xffaaaaaa
};
/** What PlatformColorParser.h and ColorPropConverter.kt make of a color. */
const ground = (value: any) => {
  for (const path of value.resource_paths) {
    const found = phone[path.replace("@android:color/", "")];
    if (path.startsWith("@") && found !== undefined) {
      return found;
    }
  }
  return value.fallback ? processColor(value.fallback) >>> 0 : 0;
};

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
  ground: ({ backgroundColor }) => ground(backgroundColor),
  under: ({ underlineColorAndroid: ink }) => (ink ? ink >>> 0 : null),
  dashes: ({ textDecorationStyle }) => textDecorationStyle,
  line: ({ textDecorationColor }) => color(textDecorationColor),
  filter: ({ filter }) =>
    filter.map((effect: any) => {
      const [[name, value]] = Object.entries<any>(effect);
      return name === "dropShadow"
        ? [
            name,
            value.offsetX,
            value.offsetY,
            value.standardDeviation ?? 0,
            color(value.color)
          ]
        : [name, value];
    }),
  blend: ({ mixBlendMode }) => mixBlendMode ?? "normal",
  // Android's other two ways only differ in how much they look for good places.
  even: ({ textBreakStrategy }) => textBreakStrategy === "balanced",
  links: ({ dataDetectorType: kind }) =>
    kind === "all" ? Object.values(found) : found[kind] ? [found[kind]] : [],
  isolated: ({ isolation }) => isolation === "isolate",
  /* setBackfaceVisibilityDependantOpacity in ReactViewGroup.kt. */
  back: ({ backfaceVisibility, transform, opacity }) => {
    const front = (transform ?? []).every(({ rotateX, rotateY }: any) => {
      const text = String(rotateX ?? rotateY ?? 0),
        turn = parseFloat(text) * (text.endsWith("rad") ? 180 / Math.PI : 1);
      return turn >= -90 && turn < 90;
    });
    return front || backfaceVisibility === "visible" ? opacity : 0;
  }
};

export const readLook: ReadLook = async (element, look) => {
  const page = nodes(await show(element));
  return facts[look](page.find((node) => node.props.nativeID === "own").props);
};
