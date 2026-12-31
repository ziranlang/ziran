import { native, signal } from "ziran";

const panel = native("window.panel") as (
  id: string,
  title: string
) => { width: number; height: number } | null;
const detach = native("window.detachPopover") as (id: string) => boolean;
const open = signal(false);
const row = "display:block;width:200px;height:50px";

function openWindows(): void {
  panel("panel", "Cursor panel");
  detach("picture");
  open.value = true;
}

const content = (width: number, height: number) => (
  <div style={`width:${width}px;height:${height}px;background:#ffffff`}>
    <button style={row}>Button</button>
    <input style={row} />
  </div>
);

export default () => (
  <window title="Cursor main" w={400} h={300}>
    <button style={row} onClick={openWindows}>
      Open
    </button>
    <div
      id="panel"
      popover="manual"
      popoverPlacement="bottom-start"
      popoverOpen={open.value}
      popoverPersistent={true}
      popoverX={0}
      popoverY={0}
    >
      {content(960, 680)}
    </div>
    <div
      id="picture"
      popover="manual"
      popoverPlacement="bottom-start"
      popoverOpen={open.value}
      popoverPersistent={true}
      popoverX={0}
      popoverY={0}
    >
      {content(300, 200)}
    </div>
  </window>
);
