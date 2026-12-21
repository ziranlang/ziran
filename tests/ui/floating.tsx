import { signal } from "ziran";
import { Dialog } from "ziran/ui/dialog";
import { Popover } from "ziran/ui/popover";

const first = signal(true),
  second = signal(false),
  menu = signal(false),
  count = signal(0);

export default (
  <window title="Floating player layers" w={600} h={480}>
    <main>
      <button id="background">Background</button>
      <Dialog
        id="first"
        open={() => first.value}
        label={() => "First"}
        width={() => 360}
        onCancel={() => {
          first.value = false;
        }}
      >
        <textarea id="dialog-editor" value="dialog draft" />
        <button
          id="nested"
          onClick={() => {
            second.value = true;
          }}
        >
          Nested
        </button>
        <button
          id="menu-anchor"
          onClick={() => {
            menu.value = true;
          }}
        >
          Menu
        </button>
        <Popover
          id="menu"
          anchor="menu-anchor"
          open={() => menu.value}
          onClose={() => {
            menu.value = false;
          }}
          width={120}
        >
          <textarea id="menu-editor" value="menu draft" />
          <button id="menu-item">Menu item</button>
        </Popover>
      </Dialog>
      <Dialog
        id="second"
        open={() => second.value}
        label={() => "Second"}
        width={() => 280}
        onCancel={() => {
          second.value = false;
        }}
      >
        <button id="second-button">Second dialog</button>
      </Dialog>
      <Popover
        id="player"
        persistent
        open={() => true}
        position={() => ({ x: 230, y: 220 })}
        width={140}
      >
        <div
          id="player-panel"
          style="position:relative;display:flex;flex-direction:column;width:140px;height:92px"
        >
          <button
            id="player-button"
            style="width:140px;height:60px;background:#0066ff;color:#ffffff"
            onClick={() => {
              count.value++;
            }}
          >
            <span id={"count-" + count.value}>Player {count.value}</span>
          </button>
          <button
            id="player-expand"
            style="position:absolute;top:60px;right:32px;width:32px;height:32px;margin:0;padding:0;border:0;box-sizing:border-box"
            onClick={() => {
              count.value += 10;
            }}
          >
            +
          </button>
          <button
            id="player-hide"
            style="position:absolute;top:60px;right:0;width:32px;height:32px;margin:0;padding:0;border:0;box-sizing:border-box"
            onClick={() => {
              count.value += 20;
            }}
          >
            −
          </button>
        </div>
      </Popover>
    </main>
  </window>
);
