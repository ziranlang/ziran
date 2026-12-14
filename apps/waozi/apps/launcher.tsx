import type { Element } from "ziran";
import type { AppEntry } from "./catalog";
import { appSections } from "./catalog";
import { appTiles } from "./tiles";
import type { TileGesture } from "./tiles";
import "./launcher.css";

export interface LauncherLabels {
  title: string;
  find: string;
  clear: string;
  list: string;
  grid: string;
  pinned: string;
  more: string;
  empty: string;
}

/** Opt into search, grouping, a layout switch and per-card actions independently.
 * The host owns the view model so opening a child does not reset it. */
export function Apps(props: {
  prefix: string;
  items: AppEntry[];
  labels: LauncherLabels;
  width: number;
  columns: number;
  pins?: string[];
  query?: string;
  search?: (value: string) => void;
  grid: boolean;
  changeLayout?: (grid: boolean) => void;
  open: (id: string) => void;
  icon: (id: string) => Element;
  actions?: (item: AppEntry, pinned: boolean) => Element;
  /** Extra class names for one card, each with a leading space. */
  cellState?: (item: AppEntry) => string;
  gesture?: (item: AppEntry) => TileGesture;
  /** Replaces the heading text, for a mode such as editing. */
  heading?: string;
  toolbar?: Element;
  /** Shown after the layout switch, at the end of the heading. */
  end?: Element;
  header?: Element;
  footer?: Element;
  showDetail?: boolean;
}) {
  const words = props.labels;
  const act = props.actions;
  const query = props.query ?? "";
  const groups = appSections(props.items, props.pins, query);
  const columns = props.grid ? Math.max(1, Math.floor(props.columns)) : 1;
  const width = Math.max(1, Math.floor((props.width - (columns - 1) * 10) / columns));
  return (
    <section
      className="apps-launcher"
      style={"width:" + props.width + "px"}
      aria-label={words.title}
    >
      <header className="apps-row apps-heading">
        <h1 className="mui-h6">{props.heading ?? words.title}</h1>
        {props.toolbar}
        {props.changeLayout === undefined ? undefined : (
          <button
            type="button"
            id={props.prefix + "layout"}
            className="mui-icon-button apps-icon"
            title={props.grid ? words.list : words.grid}
            aria-label={props.grid ? words.list : words.grid}
            onClick={() => props.changeLayout?.(!props.grid)}
          >
            <svg viewBox="0 0 24 24" width={23} height={23} aria-hidden={true}>
              <path
                d={
                  props.grid
                    ? "M4 5H5M4 12H5M4 19H5M10 5H21M10 12H21M10 19H21"
                    : "M3 3H10V10H3ZM14 3H21V10H14ZM3 14H10V21H3ZM14 14H21V21H14Z"
                }
                fill="none"
                stroke="currentColor"
                stroke-width={2}
                stroke-linecap="round"
                stroke-linejoin="round"
              />
            </svg>
          </button>
        )}
        {props.end}
      </header>
      {props.header}
      {props.search === undefined ? undefined : (
        <div className="apps-row apps-search">
          <svg width={20} height={20} viewBox="0 0 24 24" aria-hidden={true}>
            <path
              d="M17 10A7 7 0 1 1 3 10A7 7 0 1 1 17 10ZM15 15L21 21"
              fill="none"
              stroke="currentColor"
              stroke-width={2}
              stroke-linecap="round"
            />
          </svg>
          <input
            id={props.prefix + "search"}
            value={query}
            placeholder={words.find}
            aria-label={words.find}
            onInput={(text) => props.search?.(text)}
            onKeyDown={(event) => {
              if (event.key === "Escape" && query) {
                props.search?.("");
                return true;
              }
              if (event.key === "Enter" && groups.length && query.trim()) {
                props.open(groups[0].items[0].id);
                return true;
              }
              return false;
            }}
          />
          {query ? (
            <button
              className="mui-icon-button apps-icon"
              aria-label={words.clear}
              onClick={() => props.search?.("")}
            >
              ×
            </button>
          ) : undefined}
        </div>
      )}
      {groups.length ? undefined : (
        <p className="mui-body2 apps-empty" role="status">
          {words.empty}
        </p>
      )}
      {groups.map((group) => (
        <section
          key={group.pinned ? "pinned" : "catalog"}
          id={props.prefix + (group.pinned ? "group-pinned" : "group-catalog")}
          className={props.grid ? "apps-group apps-grid" : "apps-group apps-list"}
        >
          {props.pins === undefined || query.trim() ? undefined : (
            <h2 className="mui-subtitle1">
              {group.pinned ? words.pinned : words.more}
            </h2>
          )}
          {appTiles({
            items: group.items,
            columns,
            prefix: props.prefix + "open-",
            rowClass: "apps-row",
            buttonClass: "mui-text apps-open",
            style: props.grid ? "width:" + (width - 2) + "px" : undefined,
            cellClass: "mui-card mui-card-outlined apps-cell",
            cellStyle: "width:" + width + "px",
            cellState: props.cellState,
            gesture: props.gesture,
            open: props.open,
            content: (item) => [
              props.icon(item.id),
              <span className="mui-button apps-name">{item.name}</span>,
              <span
                className="mui-caption apps-detail"
                when={props.showDetail === true && !!item.detail}
              >
                {item.detail ?? ""}
              </span>
            ],
            actions: (item) =>
              act === undefined ? <span when={false} /> : act(item, group.pinned)
          })}
        </section>
      ))}
      {props.footer}
    </section>
  );
}
