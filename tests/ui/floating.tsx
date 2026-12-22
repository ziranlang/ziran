import { signal } from "ziran";
import { Dialog } from "ziran/ui/dialog";
import { Popover } from "ziran/ui/popover";

const first = signal(true),
  second = signal(false),
  menu = signal(false),
  confirm = signal(false),
  count = signal(0);

export default (
  <window title="Floating player layers" w={600} h={480}>
    <main>
      <button id="background">Background</button>
      <textarea id="background-editor" value="newest diary draft" />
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
      {/* Overlaps both dialogs beside their buttons, which stay reachable. */}
      <Popover
        id="player"
        persistent
        open={() => true}
        position={() => ({ x: 365, y: 220 })}
        width={140}
      >
        <div
          id="player-panel"
          style="position:relative;display:flex;flex-direction:column;width:140px;height:180px"
        >
          {confirm.value ? (
            <section
              id="inline-confirmation"
              role="alertdialog"
              aria-label="End this session?"
              style="position:relative;z-index:3;background:#228844;height:60px"
            >
              <button
                id="inline-cancel"
                style="width:70px;height:30px"
                onClick={() => {
                  confirm.value = false;
                }}
              >
                Cancel
              </button>
              <button
                id="inline-end"
                style="width:70px;height:30px"
                onClick={() => {
                  count.value += 100;
                  confirm.value = false;
                }}
              >
                End
              </button>
            </section>
          ) : undefined}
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
              confirm.value = true;
            }}
          >
            −
          </button>
        </div>
      </Popover>
    </main>
  </window>
);
