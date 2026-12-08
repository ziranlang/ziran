import { isObject } from "../json/json";
import type { Write } from "./outbox";

export interface RemoteWrite extends Write {
  updated_at: number;
  deleted_at: number;
}

export interface Page {
  version: number;
  cursor: string;
  records: RemoteWrite[];
}

export interface Progress {
  since: number;
  version: number;
  cursor: string;
  complete: boolean;
  count: number;
}

function integer(value: unknown): value is number {
  return (
    typeof value === "number" &&
    Math.floor(value) === value &&
    value >= 0 &&
    value <= 9007199254740991
  );
}

function validWrite(value: unknown): value is RemoteWrite {
  return (
    isObject(value) &&
    typeof value.collection === "string" &&
    value.collection !== "" &&
    typeof value.id === "string" &&
    value.id !== "" &&
    typeof value.document === "string" &&
    integer(value.updated_at) &&
    integer(value.deleted_at)
  );
}

function copy(write: RemoteWrite): RemoteWrite {
  return {
    collection: write.collection,
    id: write.id,
    updated_at: write.updated_at,
    deleted_at: write.deleted_at,
    document: write.document
  };
}
// Stage a whole download in memory. Pages cannot expose partial records to a
// store, and callers cannot mutate staged data through a returned snapshot.
// Applications own cursor syntax, page limits, schemas and authentication.
export function createInbox(since: number) {
  if (!integer(since)) {
    return undefined;
  }
  let version = since,
    cursor = "",
    complete = false;
  const rows: RemoteWrite[] = [],
    positions: Record<string, number> = {},
    cursors: Record<string, boolean> = {};
  function progress(): Progress {
    return { since, version, cursor, complete, count: rows.length };
  }
  function records(): RemoteWrite[] {
    const result: RemoteWrite[] = [];
    for (let i = 0; i < rows.length; i++) {
      result.push(copy(rows[i]));
    }
    return result;
  }
  function stage(requestCursor: string, page: Page): boolean {
    if (
      !isObject(page) ||
      complete ||
      requestCursor !== cursor ||
      !integer(page.version) ||
      page.version < version ||
      typeof page.cursor !== "string" ||
      (page.cursor !== "" && cursors["$" + page.cursor]) ||
      !Array.isArray(page.records)
    ) {
      return false;
    }
    for (let i = 0; i < page.records.length; i++) {
      if (!validWrite(page.records[i])) {
        return false;
      }
    }
    for (let i = 0; i < page.records.length; i++) {
      const row = page.records[i],
        key = "$" + JSON.stringify([row.collection, row.id]),
        at = positions[key];
      if (at !== undefined) {
        rows[at] = copy(row);
      } else {
        positions[key] = rows.length;
        rows.push(copy(row));
      }
    }
    version = page.version;
    cursor = page.cursor;
    complete = cursor === "";
    if (cursor !== "") {
      cursors["$" + cursor] = true;
    }
    return true;
  }
  return { progress, records, stage };
}
