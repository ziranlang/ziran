// Group numbered choices into rows. columns must be a positive integer.
export function gridRows(items: number[], columns: number): number[][] {
  const rows: number[][] = [];
  for (let i = 0; i < items.length; i += columns) {
    const row: number[] = [];
    for (let j = i; j < items.length && j < i + columns; j++) {
      row.push(items[j]);
    }
    rows.push(row);
  }
  return rows;
}
