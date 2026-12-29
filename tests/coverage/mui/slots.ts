import { view } from "./probe.ts";
import type { Probe } from "../components/run.ts";

const geometry: Probe["read"] = (node) => {
  const s = ((globalThis as any).ziranStyle ?? getComputedStyle)(node);
  return [node.tagName, s.position, s.width, s.height, s.borderRadius, s.opacity].join(
    "/"
  );
};
export const slots = [
  view(
    "SliderMark",
    "slider-mark-active",
    `<SliderMark id="probe" markActive />`,
    geometry,
    "SPAN/absolute/2px/2px/1px/0.8"
  ),
  view(
    "SliderThumb",
    "slider-thumb-size",
    `<SliderThumb id="probe" />`,
    geometry,
    "SPAN/absolute/20px/20px/50%/1"
  ),
  view(
    "SliderRail",
    "slider-rail-opacity",
    `<SliderRail id="probe" />`,
    (node) =>
      [
        node.tagName,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).opacity
      ].join("/"),
    "SPAN/absolute/0.38"
  ),
  view(
    "SliderTrack",
    "slider-track-border",
    `<SliderTrack id="probe" />`,
    (node) =>
      [
        node.tagName,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).borderTopWidth
      ].join("/"),
    "SPAN/absolute/1px"
  ),
  view(
    "SliderRoot",
    "slider-root-box",
    `<SliderRoot id="probe">Level</SliderRoot>`,
    (node) => {
      const s = ((globalThis as any).ziranStyle ?? getComputedStyle)(node);
      return [
        node.tagName,
        s.display,
        s.position,
        s.boxSizing,
        s.cursor,
        s.touchAction,
        node.textContent
      ].join("/");
    },
    "SPAN/inline-block/relative/content-box/pointer/none/Level"
  ),
  view(
    "SliderMarkLabel",
    "slider-mark-text",
    `<SliderMarkLabel id="probe">High limit</SliderMarkLabel>`,
    (node) =>
      [
        node.tagName,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position,
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).whiteSpace,
        node.textContent
      ].join("/"),
    "SPAN/absolute/nowrap/High limit"
  ),
  view(
    "SliderValueLabel",
    "slider-value-child",
    `<SliderValueLabel open value={42}><span id="probe"><b>Level</b></span></SliderValueLabel>`,
    (node) =>
      [
        node.firstElementChild?.textContent,
        node.querySelector("[aria-hidden=true]")?.textContent,
        node.lastElementChild?.classList.contains("MuiSlider-valueLabelOpen")
      ].join("/"),
    "Level/42/true"
  ),
  view(
    "FormLabelRoot",
    "form-label-root-target",
    `<div><FormLabelRoot id="probe" htmlFor="name">Full name</FormLabelRoot><input id="name" /></div>`,
    (node) =>
      [
        node.tagName,
        node.getAttribute("for"),
        ((globalThis as any).ziranStyle ?? getComputedStyle)(node).position,
        node.textContent,
        document.activeElement?.id
      ].join("/"),
    ["LABEL/name/relative/Full name/", "LABEL/name/relative/Full name/name"],
    { steps: ["#probe"] }
  ),
  view(
    "PopoverPaper",
    "popover-paper-bounds",
    `<PopoverPaper id="probe">Options</PopoverPaper>`,
    (node) => {
      const s = ((globalThis as any).ziranStyle ?? getComputedStyle)(node);
      return [
        node.tagName,
        s.position,
        s.overflowX,
        s.overflowY,
        s.minWidth,
        s.minHeight,
        node.textContent
      ].join("/");
    },
    "DIV/absolute/hidden/auto/16px/16px/Options"
  ),
  view(
    "PopoverRoot",
    "popover-root-escape",
    `<div><span id="probe">{reason}</span><PopoverRoot open onClose={(_event:any,why:string)=>set(why)}><div id="popover">Options</div></PopoverRoot></div>`,
    undefined,
    ["open", "escapeKeyDown"],
    {
      imports: ["useState"],
      setup: 'const [reason,set]=useState("open");',
      steps: [{ press: "#popover", key: "Escape" }]
    }
  )
];
