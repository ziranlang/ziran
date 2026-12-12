/** Stable host identities are independent of translated names and card order. */
export interface AppEntry {
  id: string;
  name: string;
  detail?: string;
}

export interface AppSection {
  pinned: boolean;
  items: AppEntry[];
}

export function appSections(
  items: AppEntry[],
  pins: string[] | undefined,
  query: string
): AppSection[] {
  const wanted = query.trim().toLowerCase();
  const top: AppEntry[] = [];
  const rest: AppEntry[] = [];
  const ordered: AppEntry[] = [];
  for (const item of items) {
    if (!item.id || ordered.some((entry) => entry.id === item.id)) {
      continue;
    }
    if (
      wanted &&
      !(item.name + " " + (item.detail ?? "") + " " + item.id)
        .toLowerCase()
        .includes(wanted)
    ) {
      continue;
    }
    ordered.push(item);
  }
  if (pins !== undefined) {
    for (const id of pins) {
      const item = ordered.find((entry) => entry.id === id);
      if (item !== undefined && !top.includes(item)) {
        top.push(item);
      }
    }
  }
  for (const entry of ordered) {
    if (!top.includes(entry)) {
      rest.push(entry);
    }
  }
  const sections: AppSection[] = [];
  if (top.length) {
    sections.push({ pinned: true, items: top });
  }
  if (rest.length) {
    sections.push({ pinned: false, items: rest });
  }
  return sections;
}

export function appRows(items: AppEntry[], columns: number): AppEntry[][] {
  const width = Math.max(1, Math.floor(columns));
  const rows: AppEntry[][] = [];
  for (let at = 0; at < items.length; at += width) {
    rows.push(items.slice(at, at + width));
  }
  return rows;
}
