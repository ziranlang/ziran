import { bounds, viewport } from "ziran/ui";
import "./popover.css";
import "./tooltip.css";

interface TooltipProps {
  id: string;
  anchor: string;
  within: string;
  open: () => boolean;
  text: () => string;
  point: () => { x: number; y: number };
  onClose: () => void;
}

// A noninteractive top-layer label. Coordinates are relative to the anchor;
// measured content is kept inside its containing chart and the viewport.
export function Tooltip(props: TooltipProps) {
  function width(): number {
    const box = bounds(props.within);
    return Math.max(1, Math.min(280, box ? box.width : viewport().width));
  }
  function visible(): boolean {
    const box = bounds(props.anchor);
    return (
      props.open() &&
      props.text().length > 0 &&
      !!box &&
      box.y < viewport().height &&
      box.y + box.height > 0
    );
  }
  function position(): { x: number; y: number } {
    const anchor = bounds(props.anchor),
      area = bounds(props.within),
      tip = bounds(props.id),
      point = props.point();
    if (!anchor || !area) {
      return { x: 0, y: 0 };
    }
    const left = Math.max(0, area.x),
      top = Math.max(0, area.y);
    const right = Math.min(viewport().width, area.x + area.width),
      bottom = Math.min(viewport().height, area.y + area.height);
    const height = tip ? tip.height : 32,
      x = anchor.x + point.x,
      y = anchor.y + point.y;
    const above = y - height - 10;
    return {
      x: Math.max(left, Math.min(right - width(), x - width() / 2)),
      y: Math.max(top, Math.min(bottom - height, above < top ? y + 10 : above))
    };
  }
  return (
    <div
      id={props.id}
      className="ziran-popover ziran-tooltip"
      role="tooltip"
      popover="manual"
      popoverOpen={visible()}
      popoverAnchor={props.anchor}
      popoverPlacement="top-start"
      popoverX={position().x}
      popoverY={position().y}
      width={width()}
      onDismiss={props.onClose}
    >
      <p>{props.text()}</p>
    </div>
  );
}
