import { native, signal, type ImageHandle, type KeyEvent } from "ziran";

const name = signal("Ada");
const escapes = signal(0);
const outside = signal(0);
const styled = signal(true);
const submits = signal(0);
const terminal = signal("");
const row = signal("");
const wheel = signal("");
const touched = signal("");

const opened = signal(false);
const wide = signal(false);
const places = signal(0);
const place = signal("");
const picture: (step: number) => ImageHandle = native("layout.picture");
let step = 0;

function touch(event: any): boolean {
  touched.value = "at " + event.offsetX + " " + event.offsetY;
  return true;
}

/* Uses a place once, however often layout runs. */
function placed(event: any): boolean {
  const next = [event.x, event.y, event.width, event.height].join(" ");
  if (next === place.value) {
    return false;
  }
  place.value = next;
  places.value++;
  return true;
}

export default (
  <window title="Layout fixes" w={640} h={2000}>
    <div id="stage" style="position:relative;width:400px;height:300px">
      <img id="empty" width={120} height={60} />
      <svg id="icon" viewBox="0 0 16 16" width={16} height={16}>
        <title>Next</title>
        <path d="M0 0 L8 8" />
      </svg>
      <svg id="step" viewBox="0 0 24 24" width={48} height={48}>
        <circle cx={12} cy={12} r={12} />
        <text id="step-number" x={12} y={16} text-anchor="middle">
          4
        </text>
      </svg>
      <span
        id="positioned"
        style="position:absolute;left:20px;top:80px;width:120px;height:40px"
      >
        Positioned
      </span>
      <div style="width:40px;height:40px">
        <img
          id="animated"
          style="width:50%"
          src={picture(0)}
          onFrame={() => ({
            offsetX: 0,
            offsetY: 0,
            source: picture(step++)
          })}
        />
      </div>
      <div id="frame" style="position:relative;width:200px;height:100px">
        <div id="cover" style="position:absolute;inset:0" />
      </div>
      <p>
        Plain <b id="bold">bold</b>
      </p>
      <p style="font-weight:700">
        <strong id="bolder">bolder</strong>
        <strong id="light" style="font-weight:400">
          light
        </strong>
      </p>
      <p id="consent">
        <label id="agree-label" for="agree">
          Agree
        </label>{" "}
        <input id="agree" type="checkbox" />
      </p>
      <p
        id="escapes"
        onDocumentKeyDown={(event: KeyEvent) => {
          if (event.key === "Escape") {
            escapes.value++;
          }
          return false;
        }}
      >
        Escapes {escapes.value}
      </p>
      <div
        id="zone"
        onClickOutside={() => {
          outside.value++;
        }}
      >
        <button id="inside">Outside {outside.value}</button>
      </div>
      <label id="wrap" style="display:inline-flex;align-items:center">
        <span style="padding:12px">
          <input id="wrapped" type="checkbox" />
        </span>
        <span style="margin-left:8px">Allow</span>
      </label>
      {styled.value ? (
        <style>
          {
            "#styled{letter-spacing:3px;word-spacing:9px}html:has(#baseline-probe){box-sizing:border-box}"
          }
        </style>
      ) : null}
      <span id="baseline-probe" hidden />
      <p id="styled">Styled</p>
      <div
        id="box-content"
        style="width:100px;height:40px;padding:10px;border:2px solid #000"
      />
      <div
        id="box-border"
        style="box-sizing:border-box;width:100px;height:40px;padding:10px;border:2px solid #000"
      />
      <div style="box-sizing:border-box">
        <div
          id="box-inherit"
          style="box-sizing:inherit;width:100px;height:40px;padding:10px"
        />
      </div>
      <button
        id="box-button"
        style="width:80px;height:36px;padding:8px;border:2px solid #000"
      >
        OK
      </button>
      <div style="display:flex;width:300px">
        <div
          id="box-flex"
          style="width:80px;height:30px;padding:10px;border:2px solid #000"
        />
      </div>
      <div
        id="scrolled"
        style="width:200px;height:30px;padding:5px 7px;overflow-y:auto"
      >
        <div
          style={"height:20px;width:" + (wide.value ? 90 : 60) + "px"}
          {...{ onLayout: placed }}
        />
        <div style="height:80px" />
      </div>
      <button id="widen" onClick={() => (wide.value = !wide.value)}>
        Widen
      </button>
      <p id="place">{places.value + ": " + place.value}</p>
      <div id="margin-row" style="display:flex;width:300px">
        <div id="margined" style="width:20px;height:20px;margin:8px 0" />
      </div>
      <div id="inset-frame" style="position:relative;width:200px;height:40px">
        <div id="one-inset" style="position:absolute;right:10px;top:0">
          <div style="width:30px;height:10px" />
        </div>
      </div>
      <div
        id="column"
        style="position:relative;display:flex;flex-direction:column;align-items:center;width:200px"
      >
        <div
          id="behind"
          style="position:absolute;left:0;right:0;top:0;height:60px;background:#010203"
          onClick={() => {}}
        />
        <div
          id="pair"
          style="position:relative;display:flex;gap:10px"
          onClick={() => {}}
        >
          <div style="width:20px;height:20px;background:#040506" />
          <div style="width:20px;height:20px;background:#040506" />
        </div>
        <button
          id="raised"
          style="position:relative;z-index:2;width:40px;background:#070809"
        />
        <div
          id="starts"
          style="position:relative;align-self:flex-start;width:30px;height:20px;background:#0a0b0c"
        />
        <div id="fills" style="align-self:stretch;height:20px" />
      </div>
      <div
        id="moving"
        style="position:relative;width:40px;height:40px;opacity:0.5;transform:scale(0.5);background:#0d0e0f"
      >
        <button id="moved" style="width:40px;height:40px" onClick={() => {}} />
      </div>
      <div id="art" style='background-image:url("/art.png");border-collapse:collapse' />
      <svg
        id="filled"
        width="16"
        height="16"
        viewBox="0 0 16 16"
        style="color:#112233;fill:currentColor"
      >
        <path d="M0 0 L8 8 L0 8 Z" />
        <path d="M8 0 L16 8 L8 8 Z" style="fill:#445566" />
      </svg>
      <button
        id="unstyle"
        onClick={() => {
          styled.value = false;
        }}
      >
        Unstyle
      </button>
      <div id="scroller" style="overflow:auto;height:100px">
        <p
          id="heading"
          style="position:sticky;top:0;margin:0;height:20px;background:#ffffff"
        >
          Today
        </p>
        {[1, 2, 3, 4, 5, 6, 7, 8, 9, 10].map((row) => (
          <p style="margin:0;height:20px">Row {row}</p>
        ))}
      </div>
      <div id="rows" style="display:table-header-group">
        <div id="row" style="display:table-row;width:200px">
          <div id="cell-a" style="display:table-cell">
            A
          </div>
          <div id="cell-b" style="display:table-cell">
            B
          </div>
        </div>
      </div>
      <input id="nick" defaultValue="Mira" />
      <textarea id="note" defaultValue="Draft" />
      <textarea
        id="grow"
        defaultValue={"one\ntwo\nthree\nfour\nfive"}
        style="field-sizing:content;line-height:20px;padding:0;border:0;min-height:2lh;max-height:4lh"
      />
      <div
        id="touched"
        style="position:relative;width:100px;height:40px;transform:scale(2);transform-origin:0 0"
        onPointerDown={(event) => touch(event)}
        onPointerMove={(event) => touch(event)}
        onPointerUp={(event) => touch(event)}
      >
        <div
          id="touched-child"
          style="position:absolute;left:20px;top:10px;width:30px;height:20px"
        />
      </div>
      <button
        id="themed"
        tabIndex={-1}
        style="appearance:-ziran-primary-button;color:#112233;width:70px;font-size:14px"
      >
        Agree and go online
      </button>
      <button
        id="themed-child"
        tabIndex={-1}
        style="appearance:-ziran-primary-button;color:#112233"
      >
        <span>Agree</span>
      </button>
      <button id="open-dialog" tabIndex={-1} onClick={() => (opened.value = true)}>
        Open
      </button>
      <dialog
        id="inset-dialog"
        open={opened.value}
        width={300}
        style="box-sizing:border-box;padding:20px"
      >
        <div id="dialog-head" style="height:44px" />
        <div
          id="dialog-corner"
          style="position:absolute;left:20px;top:20px;width:44px;height:44px"
        />
      </dialog>
      <p id="touch">{() => touched.value}</p>
      <textarea
        id="short"
        defaultValue="a"
        style="field-sizing:content;line-height:18px;padding:0;border:0;min-height:1lh"
      />
      <input
        id="name"
        value={() => name.value}
        onInput={(value: string) => {
          name.value = value;
        }}
      />
      <form
        id="signup"
        onSubmit={(event: { submitted: () => void }) => {
          submits.value++;
          event.submitted();
        }}
      >
        <input id="email" type="email" name="email" required />
        <button id="send" type="submit">
          Send
        </button>
        <p id="submits">Submits {submits.value}</p>
      </form>
      <pre
        id="terminal"
        tabIndex={0}
        onKeyDown={(event: KeyEvent) => {
          terminal.value += event.key + " ";
          return true;
        }}
        onWheel={(event: WheelEvent) => {
          wheel.value = `${event.deltaX} ${event.deltaY} ${event.ctrlKey}`;
          return true;
        }}
      >
        Terminal
      </pre>
      <div
        id="area"
        style="width:300px"
        onClick={() => {}}
        onKeyDown={(event: KeyEvent) => {
          row.value += event.key + " ";
          return false;
        }}
      >
        <input id="area-field" style="width:100px" />
        <p id="area-row" tabIndex={-1}>
          Row
        </p>
      </div>
      <p id="typed">{terminal.value}</p>
      <p id="row-typed">{row.value}</p>
      <p id="wheeled">{wheel.value}</p>
      <div style="display:flex;width:240px;height:80px;padding:4px;box-sizing:border-box">
        <div id="stretch-margin" style="width:40px;margin:6px 0">
          <div id="stretch-percent" style="height:50%" />
        </div>
        <div id="stretch-max" style="width:40px;max-height:36px" />
        <div id="stretch-min" style="width:40px;min-height:84px" />
        <div id="stretch-auto" style="width:40px;margin-top:auto;height:14px" />
        <div id="stretch-self" style="width:40px;align-self:center;height:20px" />
      </div>
      <div id="base-row" style="display:flex;align-items:baseline;gap:4px">
        <span style="font-size:12px">Lowline</span>
        <span id="base-large" style="font-size:28px">
          Highline
        </span>
        <div
          id="base-box"
          style="width:10px;height:10px;padding-bottom:4px;border-bottom:2px solid;margin-bottom:3px"
        />
        <div style="padding-top:4px">Padline</div>
        <button id="base-button" tabIndex={-1}>
          Pressline
        </button>
      </div>
      <div id="self-row" style="display:flex;align-items:flex-start;height:60px">
        <span style="font-size:12px;align-self:baseline">Selfsmall</span>
        <span id="self-large" style="font-size:28px;align-self:baseline">
          Selflarge
        </span>
        <div id="self-top" style="width:10px;height:10px;margin-top:2px" />
      </div>
      <div style="display:flex;flex-wrap:wrap;width:200px;align-items:stretch">
        <div style="width:100px;height:64px" />
        <div id="wrap-short" style="width:100px">
          First
        </div>
        <div style="width:200px">MiddleCaption</div>
        <div style="width:100px;height:64px" />
        <div style="width:100px">Last</div>
        <div style="width:200px">FinalCaption</div>
      </div>
      <button
        id="icon-button"
        style="display:flex;width:48px;height:48px;padding:0;appearance:none;border:0;background:transparent;color:#000;transition:color 1s linear"
      >
        <div id="icon-box" style="width:28px;height:28px;color:#112233" />
      </button>
      <div style="display:flex;flex-direction:column;height:180px;gap:4px">
        <div style="flex-shrink:0;margin:2px">
          <div id="kept-title" style="height:20px">
            Title
          </div>
        </div>
        <div
          id="kept-row"
          style="display:flex;align-items:center;min-height:36px;flex-shrink:0"
        >
          <div id="kept-legend" style="height:16px">
            Legend
          </div>
        </div>
        <div style="min-height:40px;flex-shrink:0">
          <div id="second-percent" style="height:50%" />
        </div>
        <div id="remaining-space" style="flex-grow:1;flex-basis:0px;min-height:0" />
      </div>
      <button id="child-button" style="display:flex;padding:0">
        <div style="width:68px;height:25px">Nested</div>
      </button>
      <div
        id="field-row"
        style="display:flex;align-items:center;height:36px;padding:0 10px;border:1px solid #d1d5db"
      >
        <input id="field-bare" style="flex:1 1 0;height:30px;border:none" />
      </div>
      <input id="field-framed" style="height:30px;border:1px solid #000" />
      <input id="field-check" type="checkbox" style="border:1px solid #000" />
      <input
        id="field-underlined"
        tabIndex={-1}
        style="height:30px;border-bottom:1px solid #000"
      />
      <div id="base-fields" style="display:flex;align-items:baseline;width:600px">
        <span style="font-size:28px">Fieldline</span>
        <input id="base-empty" tabIndex={-1} style="width:60px;border:none" />
        <input
          id="base-filled"
          tabIndex={-1}
          value="Filled"
          style="width:60px;border:none"
        />
        <input
          id="base-hint"
          tabIndex={-1}
          placeholder="Hint"
          style="width:60px;border:none"
        />
        <input id="base-off" tabIndex={-1} type="checkbox" />
        <input id="base-on" tabIndex={-1} type="checkbox" checked={true} />
        <input
          id="base-accent"
          tabIndex={-1}
          type="checkbox"
          checked={true}
          style="accent-color:#228833"
        />
        <div style="position:relative">
          Badged
          <div style="position:absolute;top:-14px;left:0">Badge</div>
        </div>
      </div>
      <div
        id="base-reverse"
        style="display:flex;flex-wrap:wrap-reverse;align-items:baseline;height:80px"
      >
        <span style="font-size:12px">Reverse</span>
        <span id="reverse-large" style="font-size:28px">
          Reversed
        </span>
      </div>
      <div
        id="base-nested"
        style="display:flex;align-items:baseline;width:900px;gap:4px;flex-shrink:0"
      >
        <span style="font-size:36px">Nestline</span>
        <div style="display:flex;align-items:center">
          <div id="nested-icon" style="width:14px;height:14px" />
          <span>Icontext</span>
        </div>
        <div>
          <div style="display:flex;align-items:center">
            <span style="font-size:10px">Firstsmall</span>
            <span style="font-size:28px">Thenlarge</span>
          </div>
        </div>
        <div style="display:flex;align-items:center">
          <span style="font-size:10px">Unaligned</span>
          <span style="font-size:28px;align-self:baseline">Aligned</span>
        </div>
        <div style="display:flex;flex-wrap:wrap-reverse;width:60px">
          <span style="width:50px;font-size:10px">Lower</span>
          <span style="width:50px;font-size:20px">Upper</span>
        </div>
        <div style="display:flex;flex-direction:column">
          <div id="nested-column" style="width:14px;height:14px" />
          <span>Under</span>
        </div>
        <div style="display:flex;flex-direction:column-reverse">
          <span style="font-size:10px">Bottom</span>
          <span style="font-size:20px">Topmost</span>
        </div>
        <div style="display:grid;grid-template-columns:20px 80px">
          <div id="nested-grid" style="height:14px;align-self:center" />
          <span style="font-size:28px">Grid</span>
        </div>
        <div id="nested-scroll" style="height:30px;overflow-y:auto">
          <div style="height:20px">Scrolls</div>
          <div style="height:80px" />
        </div>
      </div>
      <div
        id="grid-edges"
        style="display:grid;grid-template-columns:1fr 1fr;gap:13px;width:100px;flex-shrink:0"
      >
        <div id="grid-edge-a" style="height:4px" />
        <div id="grid-edge-b" style="height:4px" />
      </div>
      <div id="grid-spill" style="width:99px;overflow-x:auto;flex-shrink:0">
        <div style="display:grid;grid-template-columns:1fr 1fr">
          <div style="height:4px" />
          <div style="height:4px" />
        </div>
      </div>
    </div>
  </window>
);
