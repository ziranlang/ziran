import type { ApiProbe } from "./api.ts";

export const globalHandlers =
  `onauxclick onbeforeinput onbeforematch onbeforetoggle onblur
    oncancel oncanplay oncanplaythrough onchange onclick onclose oncommand
    oncontextlost oncontextmenu oncontextrestored oncopy oncuechange oncut
    ondblclick ondrag ondragend ondragenter ondragleave ondragover ondragstart
    ondrop ondurationchange onemptied onended onerror onfocus onformdata
    oninput oninvalid onkeydown onkeypress onkeyup onload onloadeddata
    onloadedmetadata onloadstart onmousedown onmouseenter onmouseleave onmousemove
    onmouseout onmouseover onmouseup onpaste onpause onplay onplaying onprogress
    onratechange onreset onresize onscroll onscrollend onsecuritypolicyviolation
    onseeked onseeking onselect onslotchange onstalled onsubmit onsuspend
    ontimeupdate ontoggle onvolumechange onwaiting onwheel`.split(/\s+/);
export const windowOnly = `onafterprint onbeforeprint onbeforeunload onhashchange
    onlanguagechange onmessage onmessageerror onoffline ononline onpagehide
    onpagereveal onpageshow onpageswap onpopstate onrejectionhandled onstorage
    onunhandledrejection onunload`.split(/\s+/);
export const mirrored = [
  "onblur",
  "onerror",
  "onfocus",
  "onload",
  "onresize",
  "onscroll"
];

// The prefixed property names are lowercase, while dispatch uses mixed case.
const prefixed = [
  "webkitAnimationEnd",
  "webkitAnimationIteration",
  "webkitAnimationStart",
  "webkitTransitionEnd"
];

export function handlerPrograms(): ApiProbe[] {
  const probes: ApiProbe[] = [];
  const div = 'document.createElement("div")';
  function check(owner: string, type: string, targets: string[]) {
    const name = `on${type.toLowerCase()}`;
    const body = targets
      .map(
        (target) => `{
      const el = ${target};
      let calls = "";
      el.${name} = event => {
        if (typeof event === "string") return;
        if (event.type === "${type}" && event.target === el && event.currentTarget === el) calls += "first";
        event.preventDefault();
      };
      const canceled = !el.dispatchEvent(new Event("${type}", { cancelable: true }));
      el.${name} = () => { calls += "second"; };
      el.dispatchEvent(new Event("${type}"));
      el.${name} = null;
      el.dispatchEvent(new Event("${type}"));
      if (canceled !== ${type !== "wheel" || target === div} || calls !== "firstsecond" || el.${name} !== null) passed = false;
    }`
      )
      .join("\n");
    probes.push({
      features: [`DOM attribute/${owner}.${name}`],
      body: `let passed = true;\n${body}\nprint(passed);`,
      expected: "true"
    });
  }
  for (const type of [
    ...globalHandlers.map((name) => name.slice(2)),
    "abort",
    ...prefixed
  ]) {
    const owner = mirrored.includes(`on${type}`)
      ? "GlobalEventHandlers"
      : "HTMLElement,Document,Window,GlobalEventHandlers";
    const targets = [div, "document"];
    if (type === "wheel") {
      targets.push("document.body", "document.documentElement", "window");
    }
    check(owner, type, targets);
  }
  for (const name of windowOnly) {
    check("WindowEventHandlers", name.slice(2), ["window"]);
  }
  for (const type of ["visibilitychange", "readystatechange"]) {
    check("Document", type, ["document"]);
  }
  return probes;
}
