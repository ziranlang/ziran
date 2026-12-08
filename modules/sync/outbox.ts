import { copyObject, isObject } from "../json/json";

// Payloads are immutable strings. Application schemas and transport encryption
// stay outside this module. Save this state atomically with the records it queues.
export interface Write {
  collection: string;
  id: string;
  document: string;
}

export interface PendingWrite extends Write {
  sequence: number;
}

export interface Outbox {
  [field: string]: unknown;
  version: number;
  next: number;
  writes: PendingWrite[];
}

export function emptyOutbox(): Outbox {
  return { version: 1, next: 1, writes: [] };
}

function integer(value: unknown): value is number {
  return (
    typeof value === "number" &&
    value >= 1 &&
    value <= 9007199254740991 &&
    Math.floor(value) === value
  );
}

function validWrite(value: unknown): value is Write {
  return (
    isObject(value) &&
    typeof value.collection === "string" &&
    value.collection !== "" &&
    typeof value.id === "string" &&
    value.id !== "" &&
    typeof value.document === "string"
  );
}

function key(write: Write): string {
  return "$" + JSON.stringify([write.collection, write.id]);
}

export function validOutbox(value: unknown): value is Outbox {
  if (
    !isObject(value) ||
    value.version !== 1 ||
    !integer(value.next) ||
    !Array.isArray(value.writes)
  ) {
    return false;
  }
  const seen: Record<string, boolean> = {};
  let previous = 0;
  for (let i = 0; i < value.writes.length; i++) {
    const write: unknown = value.writes[i];
    if (
      !validWrite(write) ||
      !isObject(write) ||
      !integer(write.sequence) ||
      write.sequence <= previous ||
      write.sequence >= value.next ||
      seen[key(write)]
    ) {
      return false;
    }
    previous = write.sequence;
    seen[key(write)] = true;
  }
  return true;
}
// Replacing a queued identity allocates a fresh sequence. An acknowledgement for
// its older upload can therefore never remove an edit made during that upload.
export function enqueue(before: Outbox, changes: Write[]): Outbox | undefined {
  if (!validOutbox(before)) {
    return undefined;
  }
  if (!changes.length) {
    return before;
  }
  const latest: Record<string, number> = {};
  for (let i = 0; i < changes.length; i++) {
    if (!validWrite(changes[i])) {
      return undefined;
    }
    latest[key(changes[i])] = i;
  }
  const result = copyObject(before) as Outbox,
    writes: PendingWrite[] = [];
  let next = before.next;
  for (let i = 0; i < before.writes.length; i++) {
    if (latest[key(before.writes[i])] === undefined) {
      writes.push(before.writes[i]);
    }
  }
  for (let i = 0; i < changes.length; i++) {
    const change = changes[i];
    if (latest[key(change)] !== i) {
      continue;
    }
    if (next >= 9007199254740991) {
      return undefined;
    }
    writes.push({
      sequence: next,
      collection: change.collection,
      id: change.id,
      document: change.document
    });
    next++;
  }
  result.next = next;
  result.writes = writes;
  return result;
}

export function acknowledge(before: Outbox, sequences: number[]): Outbox | undefined {
  if (!validOutbox(before)) {
    return undefined;
  }
  const acknowledged: Record<string, boolean> = {};
  for (let i = 0; i < sequences.length; i++) {
    if (!integer(sequences[i]) || sequences[i] >= before.next) {
      return undefined;
    }
    acknowledged["$" + String(sequences[i])] = true;
  }
  const result = copyObject(before) as Outbox,
    writes: PendingWrite[] = [];
  for (let i = 0; i < before.writes.length; i++) {
    const write = before.writes[i];
    if (!acknowledged["$" + String(write.sequence)]) {
      writes.push(write);
    }
  }
  if (writes.length === before.writes.length) {
    return before;
  }
  result.writes = writes;
  return result;
}
