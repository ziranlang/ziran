import { bounds, viewport } from "ziran/ui";
import type { Element } from "ziran";

export interface RowWindow {
  first: number;
  end: number;
  before: number;
  after: number;
}

export function rowWindow(
  count: number,
  rowHeight: number,
  top: number,
  height: number,
  overscan = 2
): RowWindow {
  const first = Math.min(count, Math.max(0, Math.floor(-top / rowHeight) - overscan));
  const end = Math.min(
    count,
    Math.max(first, Math.ceil((height - top) / rowHeight) + overscan)
  );
  return { first, end, before: first * rowHeight, after: (count - end) * rowHeight };
}

interface ListProps {
  id: string;
  count: () => number;
  rowHeight: number;
  render: (index: number) => Element;
}

function windowFor(props: ListProps): RowWindow {
  const box = bounds(props.id);
  return rowWindow(props.count(), props.rowHeight, box ? box.y : 0, viewport().height);
}

function indices(props: ListProps): number[] {
  const range = windowFor(props),
    rows: number[] = [];
  for (let i = range.first; i < range.end; i++) {
    rows.push(i);
  }
  return rows;
}
// Native scene styles store individual dimensions as signed 16-bit values.
// Small empty blocks preserve a long document's exact height without widening
// the scene format or allocating a node for every offscreen row.
function space(height: number): number[] {
  const blocks: number[] = [];
  while (height > 0) {
    const part = Math.min(32760, height);
    blocks.push(part);
    height -= part;
  }
  return blocks;
}

function Spacer(props: { height: () => number }) {
  return (
    <div aria-hidden={true}>
      {space(props.height()).map((height, index) => (
        <div key={`space-${index}`} height={height} />
      ))}
    </div>
  );
}

export function VirtualList(props: ListProps) {
  return (
    <div id={props.id}>
      <Spacer height={() => windowFor(props).before} />
      {indices(props).map((index) => (
        <div key={`row-${index}`} height={props.rowHeight}>
          {props.render(index)}
        </div>
      ))}
      <Spacer height={() => windowFor(props).after} />
    </div>
  );
}
