import { signal } from "ziran";
import { Dialog } from "../../modules/ui/dialog";
import { Popover } from "../../modules/ui/popover";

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
        <button
          id="player-button"
          style="width:140px;height:60px;background:#0066ff;color:#ffffff"
          onClick={() => {
            count.value++;
          }}
        >
          <span id={"count-" + count.value}>Player {count.value}</span>
        </button>
      </Popover>
    </main>
  </window>
);
