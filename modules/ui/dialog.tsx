import type { Element } from "ziran";
import { viewport } from "ziran/ui";
import "./dialog.css";

interface DialogProps {
  id: string;
  open: () => boolean;
  label: () => string;
  width: () => number;
  onCancel: () => void;
  children?: unknown;
  scrollable?: boolean;
}

// The UI host owns the top layer, focus and dismissal. App state owns open.
export function Dialog(props: DialogProps): Element {
  return (
    <dialog
      id={props.id}
      className={props.scrollable ? "ziran-dialog ziran-dialog-scroll" : "ziran-dialog"}
      open={props.open()}
      style={
        props.scrollable ? `max-height:${Math.max(1, viewport().height - 32)}px` : ""
      }
      width={props.width()}
      aria-label={props.label()}
      aria-modal={true}
      onCancel={props.onCancel}
    >
      {props.children}
    </dialog>
  );
}

export function DialogBody(props: { children?: unknown }): Element {
  return <div className="ziran-dialog-body">{props.children}</div>;
}

export function DialogActions(props: { children?: unknown }): Element {
  return <div className="ziran-dialog-actions">{props.children}</div>;
}
