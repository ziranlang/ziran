import type { Element } from "ziran";
import type { AppEntry } from "./catalog";
import { appRows } from "./catalog";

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
}) {
  function tile(item: AppEntry) {
    return (
      <button
        key={item.id}
        id={props.prefix + item.id}
        type="button"
        className={props.buttonClass}
        style={props.style}
        aria-label={item.name}
        onClick={() => props.open(item.id)}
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
            className={props.cellClass}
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
