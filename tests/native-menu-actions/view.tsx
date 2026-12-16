import { print, signal } from "ziran";
import type { Element } from "ziran";
import { Popover } from "../../modules/ui/popover";
import "./view.css";

const menu = signal<{ runtimes: boolean } | null>(null);

function open(runtimes: boolean): void {
  menu.value = { runtimes };
}

function sessionMenu(): Element | null {
  const popup = menu.value;
  if (!popup) {
    return null;
  }
  const items: Element[] = [];
  function dismiss(): void {
    menu.value = null;
  }
  function runtimes(show: boolean): void {
    if (menu.value && menu.value.runtimes !== show) {
      menu.value = { ...popup, runtimes: show };
      print("HOVER rerender");
    }
  }
  function action(name: string): void {
    print("ACTION " + name + (menu.value === null ? " dismissed" : " OPEN"));
  }
  function item(title: string, run: () => void): void {
    items.push(
      <button
        key={title}
        onPointerEnter={() => runtimes(false)}
        onClick={() => {
          dismiss();
          run();
        }}
      >
        <svg width={17} height={17} viewBox="0 0 24 24">
          <path
            d="M3 4H21V8H3ZM5 8V20H19V8M10 12H14"
            fill="none"
            stroke="currentColor"
            stroke-width={2}
          />
        </svg>
        <span>{title}</span>
      </button>
    );
  }
  item("New task", () => action("new-task"));
  item("New orchestrator", () => action("orchestrator"));
  item("Archive", () => action("archive"));
  return (
    <Popover
      id="session-menu"
      className="menu"
      width={224}
      position={() => ({ x: 80, y: 120 })}
      open={() => !!menu.value}
      onClose={dismiss}
    >
      <div className="menu-items">{items}</div>
    </Popover>
  );
}

export default (
  <window title="Native menu action regression" w={480} h={360} bg="#111111">
    <main>
      <button id="open" onClick={() => open(false)}>
        Open menu
      </button>
      <button id="open-hover" onClick={() => open(true)}>
        Open with rerender
      </button>
      {sessionMenu()}
    </main>
  </window>
);
