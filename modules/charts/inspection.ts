import { signal } from "ziran";

// One pointer inspects one chart. Tapping or keyboard activation pins the label;
// leaving clears only a transient hover. This never writes app preferences.
const current = signal({ chart: "", key: "", index: -1, pinned: false });

export function inspection(chart: string): {
  key: string;
  index: number;
  pinned: boolean;
} {
  return current.value.chart === chart
    ? current.value
    : { key: "", index: -1, pinned: false };
}

export function inspectChart(
  chart: string,
  key: string,
  index: number,
  pinned: boolean
): boolean {
  const before = current.value;
  if (
    before.chart === chart &&
    before.key === key &&
    before.index === index &&
    before.pinned === pinned
  ) {
    return false;
  }
  current.value = { chart, key, index, pinned };
  return true;
}

export function clearInspection(chart: string, hoverOnly: boolean): boolean {
  if (current.value.chart !== chart || (hoverOnly && current.value.pinned)) {
    return false;
  }
  current.value = { chart: "", key: "", index: -1, pinned: false };
  return true;
}
