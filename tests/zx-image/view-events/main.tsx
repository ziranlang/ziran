// Reports each input event of the view, so that a browser test can compare them.
import { focus, signal } from "ziran";
import { RichEditor } from "ziran/ui/rich-editor";
import quarters from "./quarters.png";

const log = (name: string, value: unknown) =>
  console.log(name + " " + JSON.stringify(value ?? null));

const dialog = signal(false);
const popover = signal(false);
const outside = signal(false);
const portal = signal(false);
const mixed = signal(true);
const checked = signal(false);
const handled = signal(true);
const title = signal("first title");
const words = signal("alpha **beta** gamma");
const slide = signal(0);
let moving = false;
const holder: { current: { id: string } | null } = { current: null };

export default (
  <window title={title.value} w={800} h={700} bg="#ffffff">
    <main
      style="position:relative;height:1600px;margin:0;padding:0"
      onDocumentKeyDown={(event) => {
        log("document", event);
        return event.key === "Escape" && event.shiftKey;
      }}
    >
      <button
        id="open"
        style="position:absolute;left:0;top:0;width:100px;height:30px"
        onClick={(event) => {
          log("click", event);
          dialog.value = true;
        }}
      >
        Open
      </button>
      <dialog
        id="dialog"
        open={dialog.value}
        closedby="any"
        style="width:300px;height:200px;background:#eeeeff"
        onCancel={() => {
          log("cancel", 1);
          dialog.value = false;
        }}
      >
        <input id="inside" />
        <button
          id="close"
          onClick={() => {
            dialog.value = false;
          }}
        >
          Close
        </button>
      </dialog>
      <button
        id="anchor"
        style="position:absolute;left:110px;top:0;width:100px;height:30px"
        onClick={() => {
          popover.value = true;
        }}
      >
        Popover
      </button>
      <div
        id="popover"
        popover="manual"
        popoverOpen={popover.value}
        popoverAnchor="anchor"
        popoverPlacement="bottom-start"
        style="width:200px;height:80px;background:#ffeeee"
        onDismiss={() => {
          log("dismiss", 1);
          popover.value = false;
        }}
      >
        <button id="item">Item</button>
      </div>
      <button
        id="watch"
        style="position:absolute;left:220px;top:0;width:100px;height:30px"
        onClick={() => {
          outside.value = true;
        }}
      >
        Watch
      </button>
      {outside.value ? (
        <div
          id="watched"
          style="position:absolute;left:220px;top:40px;width:100px;height:30px;background:#ddffdd"
          onClickOutside={() => {
            log("outside", 1);
            outside.value = false;
          }}
        >
          Watched
        </div>
      ) : null}
      <button
        id="layer"
        style="position:absolute;left:330px;top:0;width:100px;height:30px"
        onClick={() => {
          portal.value = !portal.value;
          title.value = "second title";
        }}
      >
        Portal
      </button>
      {portal.value ? (
        <div portal="body">
          <div
            id="ported"
            style="position:fixed;left:600px;top:300px;width:100px;height:30px;background:#ddddff"
            onClick={() => log("ported", 1)}
          >
            Ported
          </div>
        </div>
      ) : null}
      <div
        id="context"
        style="position:absolute;left:0;top:100px;width:200px;height:60px;background:#eeeeee"
        onContextMenu={(event) => {
          log("context", event);
          return true;
        }}
        onPointerEnter={(event) => log("enter", event)}
        onPointerLeave={(event) => log("leave", event.pointerType)}
        onPointerDown={(event) => log("down", event)}
        onPointerUp={(event) => log("up", event)}
      >
        context
      </div>
      <div
        id="wheel"
        style="position:absolute;left:210px;top:100px;width:200px;height:60px;background:#eeeeee"
        onWheel={(event) => {
          log("wheel", event);
          return handled.value;
        }}
        onPinch={(event) => {
          log("pinch", event);
          return true;
        }}
      >
        wheel
      </div>
      <button
        id="unhandled"
        style="position:absolute;left:420px;top:100px;width:100px;height:30px"
        onClick={() => {
          handled.value = false;
        }}
      >
        Unhandled
      </button>
      <div
        id="keys"
        tabIndex={0}
        style="position:absolute;left:0;top:170px;width:200px;height:30px;background:#eeeeee"
        onKeyDown={(event) => {
          log("key", event);
          return event.key === "x";
        }}
      >
        keys
      </div>
      <form
        id="form"
        style="position:absolute;left:0;top:210px;width:400px;height:40px"
        onSubmit={(event) => log("submit", typeof event)}
      >
        <input
          id="name"
          defaultValue="given"
          onInput={(text) => log("input", text)}
          onSelectionChange={(event) => log("selection", event)}
          onBlur={() => log("blur", 1)}
        />
        <button id="send" type="submit">
          Send
        </button>
      </form>
      <input
        id="mixed"
        type="checkbox"
        aria-label="mixed"
        style="position:absolute;left:420px;top:210px"
        checked={checked.value}
        indeterminate={mixed.value}
        onChange={(value) => {
          log("mixed", value);
          mixed.value = false;
          checked.value = value;
        }}
      />
      <input
        id="ticked"
        type="checkbox"
        aria-label="ticked"
        defaultChecked
        style="position:absolute;left:460px;top:210px"
        onChange={(value) => log("ticked", value)}
      />
      <div
        id="held"
        ref={holder}
        style="position:absolute;left:500px;top:210px;width:60px;height:30px"
        onClick={() => log("ref", holder.current ? holder.current.id : null)}
      >
        ref
      </div>
      <div
        id="scroller"
        style="position:absolute;left:0;top:260px;width:200px;height:100px;overflow:auto;background:#eeeeee"
        {...{ onScroll: () => log("scroll", 1) }}
      >
        <div style="height:600px">long</div>
      </div>
      <div style="position:absolute;left:220px;top:260px;width:350px;height:100px">
        <RichEditor
          id="rich"
          label="rich"
          value={() => words.value}
          onInput={(text) => {
            words.value = text;
            log("rich", text);
          }}
        />
      </div>
      <div style="position:absolute;left:0;top:380px;width:300px;height:100px">
        <img
          id="crop"
          src={quarters}
          srcX={32}
          srcY={0}
          srcWidth={32}
          srcHeight={32}
          width={64}
          height={64}
          alt="crop"
        />
        <img
          id="tinted"
          src={quarters}
          imageColor="#336699"
          width={64}
          height={64}
          alt="tinted"
        />
      </div>
      <button
        id="move"
        style="position:absolute;left:330px;top:380px;width:100px;height:30px"
        onClick={() => {
          moving = true;
          focus("name", 1);
        }}
      >
        Move
      </button>
      <div
        id="stage"
        preloadImages={() => [quarters]}
        viewTransitionTypes={["forward"]}
        style="position:absolute;left:330px;top:420px;width:100px;height:60px"
        onFrame={() => {
          if (!moving) {
            return false;
          }
          moving = false;
          slide.value++;
          return true;
        }}
      >
        <div
          id="slide"
          viewTransition={{
            name: "slide",
            onUpdate: (view: { name: string }, types: string[]) =>
              log("transition", [view, types])
          }}
          style={`width:100px;height:60px;background:${slide.value ? "#00aa00" : "#aa0000"}`}
        >
          {slide.value}
        </div>
        <div
          viewTransition={{
            name: "still",
            onUpdate: () => log("transition", "still")
          }}
        >
          still
        </div>
      </div>
      <div
        id="area"
        style="position:absolute;left:450px;top:380px;width:200px;height:100px;background:#eeeeee"
        onClick={() => log("area", 1)}
        onKeyDown={(event) => {
          log("area-key", event.key);
          return event.key === "/";
        }}
      >
        <input id="area-field" onInput={(text) => log("area-input", text)} />
        <div
          id="area-row"
          tabIndex={-1}
          style="width:200px;height:20px"
          onKeyDown={(event) => {
            log("row-key", event.key);
            return true;
          }}
        >
          <span id="area-word">row</span>
        </div>
      </div>
      <div
        id="wide"
        style="position:absolute;left:0;top:500px;width:200px;height:60px;overflow-x:auto"
      >
        <div id="wide-content" style="width:600px;height:40px;background:#dddddd">
          wide
        </div>
      </div>
    </main>
  </window>
);
