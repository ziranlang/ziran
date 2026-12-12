// Media Queries 4 §3.1: both an unknown media feature and its negation
// evaluate to unknown. A recognized query must match in exactly one polarity,
// independent of the host's preferences, input devices or color depth.
const features: Record<string, string> = {
  "-webkit-device-pixel-ratio": "2",
  "-webkit-transform-3d": "1",
  "any-hover": "hover",
  "any-pointer": "fine",
  color: "8",
  "color-gamut": "p3",
  "color-index": "0",
  "device-aspect-ratio": "16/9",
  "device-height": "1080px",
  "device-width": "1920px",
  "display-mode": "standalone",
  "display-state": "maximized",
  "dynamic-range": "high",
  "environment-blending": "opaque",
  "forced-colors": "active",
  "front-limit": "12px",
  grid: "0",
  "horizontal-viewport-segments": "2",
  hover: "hover",
  "inverted-colors": "inverted",
  monochrome: "1",
  "nav-controls": "back",
  "overflow-block": "paged",
  "overflow-inline": "scroll",
  pointer: "coarse",
  "prefers-bold-text": "bold",
  "prefers-color-scheme": "dark",
  "prefers-contrast": "more",
  "prefers-reduced-data": "reduce",
  "prefers-reduced-motion": "reduce",
  "prefers-reduced-transparency": "reduce",
  resizable: "true",
  resolution: "2dppx",
  scan: "progressive",
  scripting: "enabled",
  shape: "round",
  "ua-color-scheme": "light",
  update: "fast",
  "vertical-viewport-segments": "2",
  "video-color-gamut": "rec2020",
  "video-dynamic-range": "standard"
};

function recognition(feature: string, valid: string, invalid: string) {
  return [
    `media-recognition-${feature}`,
    feature,
    `#target{width:3px}` +
      `@media (${valid}), not (${valid}){#target{width:37px}}` +
      `@media (${valid}) and (not (${valid})){#target{width:65px}}` +
      `@media (${invalid}), not (${invalid}){#target{width:91px}}`,
    { width: 37 },
    "sheet"
  ] as const;
}

export const mediaQueries = [
  // Controls with known true and known false conditions at 1000 × 760.
  recognition("descriptors/@media/width", "width:1000px", "width:1deg"),
  recognition("descriptors/@media/height", "height:400px", "height:1s"),
  ...Object.entries(features).map(([name, value]) =>
    recognition(`descriptors/@media/${name}`, `${name}:${value}`, `${name}:bogus`)
  ),
  recognition("types/mq-boolean", "grid:1", "grid:2")
];
