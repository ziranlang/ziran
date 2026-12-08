import type { Element } from "ziran";
import "./popover.css";

export type PopoverPlacement = "bottom-start" | "bottom-end" | "top-start" | "top-end";

interface PopoverProps {
  id: string;
  anchor?: string;
  position?: () => { x: number; y: number };
  open: () => boolean;
  onClose: () => void;
  placement?: PopoverPlacement;
  width?: number | (() => number);
  className?: string;
  children?: unknown;
}

// A controlled manual HTML popover. The host supplies light dismissal and
// anchored placement; closing remains an app state transition.
export function Popover(props: PopoverProps): Element {
  return (
    <div
      id={props.id}
      className={`ziran-popover ${props.className ?? ""}`}
      popover="manual"
      popoverOpen={props.open()}
      popoverAnchor={props.anchor}
      popoverPlacement={props.placement ?? "bottom-start"}
      width={typeof props.width === "function" ? props.width() : (props.width ?? 240)}
      popoverX={props.position ? props.position().x : undefined}
      popoverY={props.position ? props.position().y : undefined}
      onDismiss={props.onClose}
    >
      {props.children}
    </div>
  );
}
