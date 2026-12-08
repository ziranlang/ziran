// Time-picker policy is independent of the UI host. -1 means no chosen time.
export function pickerClamp(value: number): number {
  return value !== Math.floor(value) || value < 0 ? -1 : Math.min(1439, value);
}

export function pickerPart(value: number, column: number): number {
  value = pickerClamp(value);
  return value < 0 ? -1 : column === 0 ? Math.floor(value / 60) : value % 60;
}

export function pickerPick(value: number, column: number, row: number): number {
  value = pickerClamp(value);
  if (row !== Math.floor(row) || row < 0 || row >= (column === 0 ? 24 : 60)) {
    return value;
  }
  if (value < 0) {
    value = 0;
  }
  return column === 0 ? row * 60 + (value % 60) : Math.floor(value / 60) * 60 + row;
}

export function pickerStep(
  value: number,
  anchor: number,
  column: number,
  delta: number
): number {
  value = pickerClamp(value);
  if (value < 0) {
    return Math.max(0, pickerClamp(anchor));
  }
  const count = column === 0 ? 24 : 60,
    row = (((pickerPart(value, column) + delta) % count) + count) % count;
  return pickerPick(value, column, row);
}

export function pickerOffset(row: number, visible: number, count: number): number {
  return Math.max(0, Math.min((count - visible) * 36, row * 36 - (visible - 1) * 18));
}
