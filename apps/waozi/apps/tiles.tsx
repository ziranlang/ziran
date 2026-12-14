import type { ClickEvent, Element, KeyEvent, PointerEvent } from "ziran";
import type { AppEntry } from "./catalog";
import { appRows } from "./catalog";

/** A host that drags or holds tiles takes over the pointer and the click of
 * a tile; opening the app is then its decision. */
export interface TileGesture {
  onPointerDown: (event: PointerEvent) => void;
  onPointerMove: (event: PointerEvent) => false | void;
  onPointerUp: (event: PointerEvent) => void;
  onPointerCancel: () => void;
  onClick: (event: ClickEvent) => void;
  onKeyDown?: (event: KeyEvent) => boolean;
}

/** Only IDs from the supplied catalog can be opened. Widgets, artwork,
 * persistence and app lifecycle remain the responsibility of the host. */
export function appTiles(props: {
  items: AppEntry[];
  columns: number;
  prefix: string;
  rowClass: string;
  buttonClass: string;
  style?: string;
  open: (id: string) => void;
  content: (item: AppEntry) => Element | Element[];
  actions?: (item: AppEntry) => Element;
  cellClass?: string;
  cellStyle?: string;
  cellState?: (item: AppEntry) => string;
  gesture?: (item: AppEntry) => TileGesture;
}) {
  function tile(item: AppEntry) {
    const gesture = props.gesture?.(item);
    return (
      <button
        key={item.id}
        id={props.prefix + item.id}
        type="button"
        className={props.buttonClass}
        style={props.style}
        aria-label={item.name}
        onPointerDown={gesture?.onPointerDown}
        onPointerMove={gesture?.onPointerMove}
        onPointerUp={gesture?.onPointerUp}
        onPointerCancel={gesture?.onPointerCancel}
        onKeyDown={gesture?.onKeyDown}
        onClick={gesture === undefined ? () => props.open(item.id) : gesture.onClick}
      >
        {props.content(item)}
      </button>
    );
  }
  return appRows(props.items, props.columns).map((row) => (
    <div className={props.rowClass} key={row[0].id}>
      {row.map((item) =>
        props.actions === undefined ? (
          tile(item)
        ) : (
          <div
            id={props.prefix + "card-" + item.id}
            className={
              props.cellState === undefined
                ? props.cellClass
                : (props.cellClass ?? "") + props.cellState(item)
            }
            style={props.cellStyle}
            key={item.id}
          >
            {tile(item)}
            {props.actions(item)}
          </div>
        )
      )}
    </div>
  ));
}
