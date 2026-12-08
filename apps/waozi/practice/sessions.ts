import { parseJson } from "ziran";
import { copyObject, isObject } from "../../../modules/json/json";
import { orderedIndices } from "../../../modules/records/order";
import { byteLength } from "../../../modules/text/utf8";
import { calendarDate, dayOrdinal } from "../../../modules/time/calendar";
import { parseRfc3339 } from "../../../modules/time/rfc3339";
import { formatUtc } from "../../../modules/time/utc";

// These names and IDs are part of the original Breeze Practice data format.
export const sessionCollection = "private.inbe.v1.sessions";
export const maxRounds = 12;
const activityNames = [
  "exercise_wim_hof",
  "exercise_meditation",
  "exercise_sun_salutation",
  "exercise_patterns",
  "exercise_tai_chi",
  "exercise_astral_projection",
  "exercise_workout"
];
const defaultOrder = [0, 3, 1, 2, 4, 5, 6];

export interface Details {
  [field: string]: unknown;
  version: number;
  duration_seconds: number;
  repetitions: number;
  start_seconds: number;
  end_seconds: number;
  cycles: number;
  item: string;
  title: string;
}

export interface Session {
  id: string;
  activity: number;
  local_date: number;
  started_at: number;
  updated_at: number;
  mood: number;
  rounds: number[];
  details: Details;
}

export function activities(): { activity: number; key: string }[] {
  const result: { activity: number; key: string }[] = [];
  for (let i = 0; i < defaultOrder.length; i++) {
    const activity = defaultOrder[i];
    result.push({ activity, key: activityNames[activity] });
  }
  return result;
}

function bounded(value: unknown, min: number, max: number): value is number {
  return (
    typeof value === "number" &&
    Math.floor(value) === value &&
    value >= min &&
    value <= max
  );
}

export function emptyDetails(): Details {
  return {
    version: 0,
    duration_seconds: 0,
    repetitions: 0,
    start_seconds: 0,
    end_seconds: 0,
    cycles: 0,
    item: "",
    title: ""
  };
}

function sessionDetails(value: unknown): Details | undefined {
  if (!isObject(value) || value.version !== 1) {
    return emptyDetails();
  }
  if (
    !bounded(value.duration_seconds, 0, 864000) ||
    !bounded(value.repetitions, 0, 1000) ||
    !bounded(value.start_seconds, 0, 3600) ||
    !bounded(value.end_seconds, 0, 3600) ||
    !bounded(value.cycles, 0, 1000000) ||
    typeof value.item !== "string" ||
    byteLength(value.item) >= 96 ||
    typeof value.title !== "string" ||
    byteLength(value.title) >= 160
  ) {
    return undefined;
  }
  return {
    version: 1,
    duration_seconds: value.duration_seconds,
    repetitions: value.repetitions,
    start_seconds: value.start_seconds,
    end_seconds: value.end_seconds,
    cycles: value.cycles,
    item: value.item,
    title: value.title
  };
}

export function readSession(id: string, text: string): Session | undefined {
  const parsed = parseJson(text);
  if (!parsed.ok || !isObject(parsed.value)) {
    return undefined;
  }
  const row = parsed.value;
  if (
    id === "" ||
    row.id !== id ||
    !bounded(row.activity, 0, 2147483647) ||
    !bounded(row.local_date, 10101, 99991231) ||
    calendarDate(dayOrdinal(row.local_date)) !== row.local_date ||
    typeof row.started_at !== "string" ||
    !Array.isArray(row.rounds) ||
    row.rounds.length > maxRounds ||
    (row.deleted_at !== undefined && row.deleted_at !== 0)
  ) {
    return undefined;
  }
  const started = Math.floor(parseRfc3339(row.started_at) / 1000);
  const updated =
    typeof row.updated_at === "string"
      ? Math.floor(parseRfc3339(row.updated_at) / 1000)
      : started;
  const details = sessionDetails(row.details);
  if (!(started > 0 && updated > 0) || details === undefined) {
    return undefined;
  }
  const seconds: number[] = [],
    indices: string[] = [];
  for (let i = 0; i < row.rounds.length; i++) {
    const round: unknown = row.rounds[i];
    if (
      !isObject(round) ||
      !bounded(round.round_index, 0, 2147483647) ||
      !bounded(round.hold_seconds, 1, 2147483647)
    ) {
      return undefined;
    }
    seconds.push(round.hold_seconds);
    indices.push(String(10000000000 + round.round_index));
  }
  const order = orderedIndices(indices),
    rounds: number[] = [];
  for (let i = 0; i < order.length; i++) {
    if (i > 0 && indices[order[i - 1]] === indices[order[i]]) {
      return undefined;
    }
    rounds.push(seconds[order[i]]);
  }
  return {
    id,
    activity: row.activity,
    local_date: row.local_date,
    started_at: started,
    updated_at: updated,
    mood: bounded(row.mood_after, 1, 5) ? row.mood_after : 0,
    rounds,
    details
  };
}

export function validRounds(rounds: number[]): boolean {
  if (rounds.length < 1 || rounds.length > maxRounds) {
    return false;
  }
  for (let i = 0; i < rounds.length; i++) {
    if (!bounded(rounds[i], 1, 2147483647)) {
      return false;
    }
  }
  return true;
}

function multiplyHash(hash: number): number {
  // 16777619 = 2^24 + 403. Reduce the product to 32 bits without
  // overflowing the integer precision of a JavaScript number.
  return (hash * 403 + ((hash & 255) << 24)) >>> 0;
}

// Change the original payload without rewriting fields owned by Practice.
export function replaceRounds(
  id: string,
  text: string,
  rounds: number[],
  updated: number
): string | undefined {
  if (!validRounds(rounds) || !bounded(updated, 1, 253402300799)) {
    return undefined;
  }
  const current = readSession(id, text),
    parsed = parseJson(text);
  if (
    current === undefined ||
    current.rounds.length === 0 ||
    updated <= current.updated_at ||
    !parsed.ok ||
    !isObject(parsed.value)
  ) {
    return undefined;
  }
  const row = copyObject(parsed.value);
  const recorded: { round_index: number; breaths: number; hold_seconds: number }[] = [];
  let hash = 2166136261;
  for (let i = 0; i < rounds.length; i++) {
    const seconds = rounds[i];
    hash = multiplyHash(hash ^ (seconds & 255));
    hash = multiplyHash(hash ^ ((seconds >>> 8) & 255));
    recorded.push({ round_index: i, breaths: 0, hold_seconds: seconds });
  }
  row.rounds = recorded;
  row.rounds_hash = String(hash);
  row.updated_at = formatUtc(updated * 1000);
  return JSON.stringify(row);
}
