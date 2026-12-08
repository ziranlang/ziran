// Shared codecs for day:count records and comma-separated numeric metadata.
export function unsignedInteger(text: string): number {
  if (!text.length) {
    return -1;
  }
  let result = 0;
  for (let i = 0; i < text.length; i++) {
    const digit = text.charCodeAt(i) - 48;
    if (digit < 0 || digit > 9) {
      return -1;
    }
    result = result * 10 + digit;
    if (result > 2147483647) {
      return -1;
    }
  }
  return result;
}

export function recordGet(records: string, day: number): number {
  let start = 0;
  while (start < records.length) {
    let end = records.indexOf(",", start);
    if (end < 0) {
      end = records.length;
    }
    const separator = records.indexOf(":", start);
    if (
      separator >= start &&
      separator < end &&
      unsignedInteger(records.slice(start, separator)) === day
    ) {
      return Math.max(0, unsignedInteger(records.slice(separator + 1, end)));
    }
    start = end + 1;
  }
  return 0;
}

export function recordSet(records: string, day: number, value: number): string {
  let out = "",
    start = 0;
  while (start < records.length) {
    let end = records.indexOf(",", start);
    if (end < 0) {
      end = records.length;
    }
    const separator = records.indexOf(":", start);
    if (
      separator >= start &&
      separator < end &&
      unsignedInteger(records.slice(start, separator)) !== day
    ) {
      if (out.length) {
        out += ",";
      }
      out += records.slice(start, end);
    }
    start = end + 1;
  }
  if (value > 0) {
    if (out.length) {
      out += ",";
    }
    out += `${day}:${value}`;
  }
  return out;
}

export function metaGet(meta: string, index: number): number {
  if (index < 0) {
    return 0;
  }
  let start = 0;
  for (let i = 0; i < index; i++) {
    start = meta.indexOf(",", start);
    if (start < 0) {
      return 0;
    }
    start++;
  }
  let end = meta.indexOf(",", start);
  if (end < 0) {
    end = meta.length;
  }
  return Math.max(0, unsignedInteger(meta.slice(start, end)));
}

export function metaSet(meta: string, index: number, value: number): string {
  if (index < 0) {
    return meta;
  }
  let count = meta.length ? 1 : 0;
  for (let i = 0; i < meta.length; i++) {
    if (meta.charCodeAt(i) === 44) {
      count++;
    }
  }
  count = Math.max(count, index + 1);
  let out = "";
  for (let i = 0; i < count; i++) {
    if (i) {
      out += ",";
    }
    out += i === index ? value : metaGet(meta, i);
  }
  return out;
}
