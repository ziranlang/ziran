// The LOCALE builtin over the browser's own Intl, so that a page needs no locale data.
// "Locale data" in the ZX specification's builtins.md describes every operation. An
// operand that Intl rejects gives undefined.

type Runs = number[];
type Text = [text: string, runs: Runs];
type Fields = Record<string, unknown>;
type Part = { type: string; value: string; source?: string };

const LONG_SHORT_NARROW = ["long", "short", "narrow"];
const STYLES = ["full", "long", "medium", "short"];
const VALUE_KINDS = [
  "calendar",
  "collation",
  "currency",
  "timeZone",
  "numberingSystem"
];
const LIST_KINDS = ["conjunction", "disjunction", "unit"];
const RELATIVE_UNITS = [
  "year",
  "quarter",
  "month",
  "week",
  "day",
  "hour",
  "minute",
  "second"
];
const NAME_KINDS = [
  "region",
  "script",
  "language",
  "calendar",
  "currency",
  "dateTimeField"
];
const NAME_FIELDS = [
  "era",
  "year",
  "quarter",
  "month",
  "weekOfYear",
  "weekOfMonth",
  "weekday",
  "dayOfYear",
  "dayOfWeekInMonth",
  "day",
  "dayPeriod",
  "hour",
  "minute",
  "second",
  "fractionalSecond",
  "timeZoneName"
];
const BOUNDARIES = ["grapheme", "word", "sentence"];
const FORMS = ["NFC", "NFD", "NFKC", "NFKD"];

/** The names of the fields of formatted text, at the numbers the operations give. */
const FIELDS = [
  "literal",
  "integer",
  "fraction",
  "decimal",
  "exponentSeparator",
  "exponentMinusSign",
  "exponentInteger",
  "group",
  "currency",
  "percentSign",
  "perMilleSign",
  "minusSign",
  "unit",
  "compact",
  "approximatelySign",
  "plusSign",
  "infinity",
  "nan",
  "element",
  "era",
  "year",
  "month",
  "day",
  "weekday",
  "hour",
  "minute",
  "second",
  "fractionalSecond",
  "dayPeriod",
  "timeZoneName",
  "relatedYear",
  "yearName"
];
const SIDES = ["shared", "startRange", "endRange"];

// Intl's objects are slow to make and programs ask for the same few again and again.
const MAX_KEPT = 128;
const kept = new Map<string, unknown>();

function keep<T>(key: string, make: () => T): T {
  let value = kept.get(key) as T | undefined;
  if (value === undefined) {
    if (kept.size === MAX_KEPT) {
      kept.clear();
    }
    kept.set(key, (value = make()));
  }
  return value;
}

function formatted(parts: Iterable<Part>): Text {
  let text = "";
  const runs: Runs = [];
  for (const { type, value, source } of parts) {
    text += value;
    runs.push(
      text.length,
      Math.max(FIELDS.indexOf(type), 0),
      Math.max(SIDES.indexOf(source!), 0)
    );
  }
  return [text, runs];
}

/* Tags. */

/** The subtags of the Unicode extension: a list for its attributes, then one for each
 * key with its type. `rest` is the tag without that extension. */
function extension(tag: string): { rest: string[]; keys: string[][] } {
  const subtags = tag.split("-");
  const singleton = subtags.findIndex((subtag) => subtag.length === 1);
  const keys: string[][] = [[]];
  let at = singleton < 0 || subtags[0] === "x" ? subtags.length : singleton;
  while (at < subtags.length && subtags[at] !== "u" && subtags[at] !== "x") {
    at++;
  }
  if (subtags[at] !== "u") {
    return { rest: subtags, keys };
  }
  let end = at + 1;
  for (; end < subtags.length && subtags[end].length > 1; end++) {
    if (subtags[end].length === 2) {
      keys.push([]);
    }
    keys.at(-1)!.push(subtags[end]);
  }
  return { rest: [...subtags.slice(0, at), ...subtags.slice(end)], keys };
}

function withKeys(rest: string[], keys: string[][]): string {
  const at = rest.indexOf("x");
  const end = at < 0 ? rest.length : at;
  const own = keys.flat();
  return [
    ...rest.slice(0, end),
    ...(own.length ? ["u", ...own] : []),
    ...rest.slice(end)
  ].join("-");
}

function changedTag(
  text: string,
  language?: string,
  script?: string,
  region?: string,
  types?: ArrayLike<string>
): string {
  let tag = Intl.getCanonicalLocales(text)[0];
  if (language !== undefined || script !== undefined || region !== undefined) {
    tag = new Intl.Locale(tag, { language, script, region }).toString();
  }
  if (!types?.length) {
    return tag;
  }
  const { rest, keys } = extension(tag);
  for (let i = 0; i + 1 < types.length; i += 2) {
    const key = types[i].toLowerCase();
    const type = types[i + 1];
    if (!/^[a-z\d][a-z]$/.test(key) || !/^[a-z\d]{3,8}(-[a-z\d]{3,8})*$/i.test(type)) {
      throw RangeError("invalid locale key");
    }
    const same = keys.findIndex((known, at) => at > 0 && known[0] === key);
    keys.splice(same < 0 ? keys.length : same, same < 0 ? 0 : 1, [key, type]);
  }
  return Intl.getCanonicalLocales(withKeys(rest, keys))[0];
}

function tagPart(text: string, part: number | string): string | undefined {
  const tag = Intl.getCanonicalLocales(text)[0];
  if (part === "x") {
    return /(?:^|-)x-(.*)/.exec(tag)?.[1];
  }
  if (typeof part === "string") {
    const found = extension(tag).keys.find((key, at) => at > 0 && key[0] === part);
    return found && (found.slice(1).join("-") || "true");
  }
  const locale = new Intl.Locale(tag);
  return [locale.baseName, locale.language, locale.script, locale.region][part];
}

function availableTag(tag: string, service = 0): string | undefined {
  const base = new Intl.Locale(tag).baseName;
  return keep(`available ${service} ${base}`, () => {
    // They share this part, but not one signature that TypeScript could call.
    const constructor = (
      service === 1
        ? Intl.Collator
        : service === 2
          ? Intl.PluralRules
          : Intl.NumberFormat
    ) as typeof Intl.NumberFormat;
    const options = { localeMatcher: "lookup" } as const;
    return constructor.supportedLocalesOf(base, options).length
      ? [new constructor(base, options).resolvedOptions().locale]
      : [undefined];
  })[0];
}

function defaults(tag?: string): string[] {
  const { locale, numberingSystem, calendar } = keep(`defaults ${tag}`, () =>
    new Intl.DateTimeFormat(tag).resolvedOptions()
  );
  return [tag ?? locale, numberingSystem, calendar];
}

/* Numbers. */

const ROUNDINGS: Record<string, string> = {
  ceiling: "ceil",
  floor: "floor",
  up: "expand",
  down: "trunc",
  "half-ceiling": "halfCeil",
  "half-floor": "halfFloor",
  "half-up": "halfExpand",
  "half-down": "halfTrunc",
  "half-even": "halfEven"
};
const SIGNS: Record<string, string> = {
  auto: "auto",
  always: "always",
  never: "never",
  "except-zero": "exceptZero",
  negative: "negative"
};
const UNIT_WIDTHS: Record<string, Fields> = {
  "iso-code": { currencyDisplay: "code" },
  narrow: { currencyDisplay: "narrowSymbol", unitDisplay: "narrow" },
  short: { currencyDisplay: "symbol", unitDisplay: "short" },
  "full-name": { currencyDisplay: "name", unitDisplay: "long" }
};

const count = (text: string, mark: string) => text.split(mark).length - 1;

/** The options for digits of a precision such as ".00##/@@#r/w". */
function precision(word: string): Fields {
  const [first, ...more] = word.split("/");
  const options: Fields = {};
  const fraction = /^\.(0*)(#*)$/.exec(first);
  if (first === "precision-increment") {
    const increment = more.shift()!;
    const digits = increment.length - 1 - increment.indexOf(".");
    options.roundingIncrement = Number(increment.replace(".", ""));
    options.minimumFractionDigits = options.maximumFractionDigits = increment.includes(
      "."
    )
      ? digits
      : 0;
  } else if (first === "precision-integer") {
    options.minimumFractionDigits = options.maximumFractionDigits = 0;
  } else if (fraction) {
    options.minimumFractionDigits = fraction[1].length;
    options.maximumFractionDigits = first.length - 1;
  } else {
    more.unshift(first);
  }
  for (const rule of more) {
    if (rule === "w") {
      options.trailingZeroDisplay = "stripIfInteger";
    } else if (/^@+#*[rs]?$/.test(rule)) {
      options.minimumSignificantDigits = count(rule, "@");
      options.maximumSignificantDigits = count(rule, "@") + count(rule, "#");
      if (/[rs]$/.test(rule)) {
        options.roundingPriority = rule.endsWith("r")
          ? "morePrecision"
          : "lessPrecision";
      }
    } else {
      throw RangeError(`unknown number skeleton: ${word}`);
    }
  }
  return options;
}

/** The options of Intl for a number skeleton. Those that ask for what Intl does anyway
 * are left out, as older browsers refuse the newest of them. */
function numberOptions(skeleton: string): Fields {
  const options: Fields = {};
  const words = skeleton.split(" ").filter(Boolean);
  const compact = words.some((word) => word.startsWith("compact-"));
  for (const word of words) {
    const [stem, value] = word.split("/");
    if (stem === "percent") {
      // Without a scale the number is a count of hundredths already.
      Object.assign(
        options,
        words.includes("scale/100")
          ? { style: "percent" }
          : { style: "unit", unit: "percent" }
      );
    } else if (word === "scale/100" && words.includes("percent")) {
      continue;
    } else if (stem === "currency" || stem === "unit") {
      Object.assign(options, { style: stem, [stem]: value });
    } else if (stem.startsWith("unit-width-")) {
      Object.assign(options, UNIT_WIDTHS[stem.slice(11)]);
    } else if (compact && stem.startsWith("compact-")) {
      Object.assign(options, { notation: "compact", compactDisplay: stem.slice(8) });
    } else if (stem === "scientific" || stem === "engineering") {
      options.notation = stem;
    } else if (stem === "group-off") {
      options.useGrouping = false;
    } else if (stem === "group-on-aligned") {
      options.useGrouping = true;
    } else if (stem === "group-min2") {
      if (!compact) {
        options.useGrouping = "min2";
      }
    } else if (stem.startsWith("sign-")) {
      let sign = stem.slice(5);
      if (sign.startsWith("accounting")) {
        options.currencySign = "accounting";
        sign = sign.slice(11) || "auto";
      }
      if (sign !== "auto") {
        options.signDisplay = SIGNS[sign];
      }
    } else if (stem.startsWith("rounding-mode-")) {
      if (stem !== "rounding-mode-half-up") {
        options.roundingMode = ROUNDINGS[stem.slice(14)];
      }
    } else if (stem === "integer-width") {
      options.minimumIntegerDigits = count(value, "0");
    } else if (
      stem !== "group-auto" &&
      !(compact && word === "precision-integer/@#r")
    ) {
      Object.assign(options, precision(word));
    }
  }
  if (options.style !== "currency") {
    delete options.currencyDisplay;
  }
  if (options.style !== "unit") {
    delete options.unitDisplay;
  }
  return options;
}

type Decimal = number | bigint;

/** Every digit of a decimal string, where the browser can format one. */
function decimal(value: number | string): Decimal {
  if (typeof value === "number" || "formatRange" in Intl.NumberFormat.prototype) {
    return value as Decimal;
  }
  return /^[-+]?\d+$/.test(value) ? BigInt(value.replace("+", "")) : Number(value);
}

function numberText(
  tag: string,
  skeleton: string,
  value: number | string,
  last?: number | string
): Text {
  const format = keep(
    `number ${tag} ${skeleton}`,
    () => new Intl.NumberFormat(tag, numberOptions(skeleton))
  );
  return formatted(
    last === undefined
      ? format.formatToParts(decimal(value))
      : format.formatRangeToParts(decimal(value), decimal(last))
  );
}

function plural(tag: string, kind: number, skeleton = ""): Intl.PluralRules {
  return keep(
    `plural ${tag} ${kind} ${skeleton}`,
    () =>
      new Intl.PluralRules(tag, {
        ...numberOptions(skeleton),
        type: kind ? "ordinal" : "cardinal"
      })
  );
}

/* Dates. */

const HOUR_LETTERS: Record<string, string> = { h11: "K", h12: "h", h23: "H", h24: "k" };
const HOUR_CYCLES: Record<string, string> = { K: "h11", h: "h12", H: "h23", k: "h24" };
/** The field of each letter in formatted text. */
const LETTER_FIELDS: Record<string, string> = {
  G: "era",
  y: "year",
  r: "relatedYear",
  U: "yearName",
  M: "month",
  L: "month",
  E: "weekday",
  c: "weekday",
  d: "day",
  a: "dayPeriod",
  B: "dayPeriod",
  b: "dayPeriod",
  h: "hour",
  H: "hour",
  K: "hour",
  k: "hour",
  m: "minute",
  s: "second",
  S: "fractionalSecond",
  z: "timeZoneName",
  O: "timeZoneName",
  v: "timeZoneName"
};
const ZONE_LETTERS: Record<string, string[]> = {
  z: ["short", "long"],
  O: ["shortOffset", "longOffset"],
  v: ["shortGeneric", "longGeneric"]
};
/** The order of the fields in a skeleton. */
const SKELETON_ORDER = "GyrUMLEcdBbhHKkmsSzOv";

type Item = { letter: string; text: string };
/** Intl neither takes a pattern nor tells one. The patterns made here begin with quoted
 * text that names what they come from, a skeleton or the numbers of two styles, and
 * Intl formats from that. */
type Pattern = { note?: string; items: Item[] };

function readPattern(pattern: string): Pattern {
  const [, note] = /^'\u0002([^']*)'/.exec(pattern) ?? [];
  const items: Item[] = [];
  const add = (letter: string, text: string) => {
    const last = items.at(-1);
    if (last?.letter === letter) {
      last.text += text;
    } else {
      items.push({ letter, text });
    }
  };
  const rest = note === undefined ? pattern : pattern.slice(note.length + 3);
  for (const [part] of rest.matchAll(/''|'(?:[^']|'')*'?|[^]/g)) {
    if (part === "''") {
      add("", "'");
    } else if (part[0] === "'") {
      add("", part.replace(/^'|'$/g, "").replaceAll("''", "'"));
    } else {
      add(/[a-z]/i.test(part) ? part : "", part);
    }
  }
  return { note, items };
}

const letters = (items: Item[]) =>
  items.map(({ letter, text }) => (letter ? text : "")).join("");

/** The options of Intl for the fields of a skeleton or a pattern. */
function fieldOptions(items: Item[]): Fields {
  const options: Fields = {};
  for (const { letter, text } of items) {
    const digits = text.length === 2 ? "2-digit" : "numeric";
    const words = ["short", "long", "narrow"][Math.max(text.length - 3, 0)];
    if ("yrUdms".includes(letter || "?")) {
      options[letter === "r" || letter === "U" ? "year" : LETTER_FIELDS[letter]] =
        digits;
    } else if ("GEcBb".includes(letter || "?")) {
      options[LETTER_FIELDS[letter]] = words;
    } else if (letter === "M" || letter === "L") {
      options.month = text.length > 2 ? words : digits;
    } else if (letter in HOUR_CYCLES || letter === "j") {
      options.hour = digits;
      options.hourCycle = HOUR_CYCLES[letter];
    } else if (letter === "S") {
      options.fractionalSecondDigits = Math.min(text.length, 3);
    } else if (letter in ZONE_LETTERS) {
      options.timeZoneName = ZONE_LETTERS[letter][text.length > 3 ? 1 : 0];
    } else if (letter && letter !== "a") {
      throw RangeError(`unknown date field: ${letter}`);
    }
  }
  return options;
}

/** The options of Intl for a pattern or a skeleton. */
function dateOptions(tag: string, { note, items }: Pattern): Fields {
  if (note === undefined) {
    return fieldOptions(items);
  }
  const [, date, time] = /^=(-?\d),(-?\d)$/.exec(note) ?? [];
  const options = date
    ? { dateStyle: STYLES[+date], timeStyle: STYLES[+time] }
    : fieldOptions(readPattern(note).items);
  const hour = items.find(({ letter }) => letter in HOUR_CYCLES)?.letter;
  if (hour) {
    const own = new Intl.DateTimeFormat(tag, options).resolvedOptions().hourCycle;
    if (own !== HOUR_CYCLES[hour]) {
      (options as Fields).hourCycle = HOUR_CYCLES[hour];
    }
  }
  return options;
}

/** The letters of a formatted field. KNOWN holds the options that Intl reports. */
function fieldLetters(type: string, value: string, known: Fields): string {
  const option = known[type] as string | undefined;
  const digits = /^\p{Nd}+$/u.test(value);
  const words = option === "long" ? 4 : option === "narrow" ? 5 : 3;
  const number = option ? option === "2-digit" : [...value].length === 2;
  const letter =
    type === "hour"
      ? HOUR_LETTERS[known.hourCycle as string]
      : type === "dayPeriod"
        ? "aB"[option ? 1 : 0]
        : Object.keys(LETTER_FIELDS).find((key) => LETTER_FIELDS[key] === type);
  switch (type) {
    case "era":
    case "weekday":
      return letter!.repeat(words);
    case "month":
      return letter!.repeat(
        (option ? /numeric|2-digit/.test(option) : digits) ? (number ? 2 : 1) : words
      );
    case "year":
    case "day":
    case "hour":
    case "minute":
    case "second":
      return letter!.repeat(number ? 2 : 1);
    case "relatedYear":
    case "yearName":
      return letter!;
    case "fractionalSecond":
      return letter!.repeat([...value].length);
    case "dayPeriod":
      return letter!.repeat(option ? words : 1);
    case "timeZoneName": {
      const form = option ?? "short";
      const [zone] = Object.entries(ZONE_LETTERS).find(([, forms]) =>
        forms.includes(form)
      )!;
      return zone.repeat(form.startsWith("long") ? 4 : 1);
    }
    default:
      return /[a-z']/i.test(value) ? `'${value.replaceAll("'", "''")}'` : value;
  }
}

// Every number in it has one digit.
const SAMPLE = Date.UTC(2003, 8, 5, 6, 7, 8);

/** The pattern of a skeleton, or of a note for the styles. */
function datePattern(tag: string, skeleton: string): string {
  return keep(`pattern ${tag} ${skeleton}`, () => {
    const pattern = readPattern(skeleton);
    const options = dateOptions(tag, pattern);
    const format = new Intl.DateTimeFormat(tag, { ...options, timeZone: "UTC" });
    const known = format.resolvedOptions() as unknown as Fields;
    const fields = format
      .formatToParts(SAMPLE)
      .map(({ type, value }) => fieldLetters(type, value, known));
    return `'\u0002${pattern.note ?? letters(pattern.items)}'${fields.join("")}`;
  });
}

function skeletonOf(pattern: string): string {
  const { note, items } = readPattern(pattern);
  const order = ({ letter }: Item) => SKELETON_ORDER.indexOf(letter);
  const fields = items
    .filter((item) => order(item) >= 0)
    .sort((a, b) => order(a) - order(b));
  return (note === undefined ? "" : `'\u0002${note}'`) + letters(fields);
}

function dateFormat(tag: string, pattern: string, zone: string) {
  return keep(`date ${tag} ${zone} ${pattern}`, () => {
    const read = readPattern(pattern);
    const options = dateOptions(tag, read);
    // Offsets have a name of their own in Unicode's data.
    const timeZone = zone.replace(/^GMT(?=[-+]\d)/, "");
    return { ...read, format: new Intl.DateTimeFormat(tag, { ...options, timeZone }) };
  });
}

function dateText(tag: string, pattern: string, zone: string, time: number): Text {
  const { note, items, format } = dateFormat(tag, pattern, zone);
  const parts = format.formatToParts(time);
  if (note !== undefined) {
    return formatted(parts);
  }
  // A pattern of the program's own: put the browser's fields where it has them.
  return formatted(
    items.map(({ letter, text }) => {
      const type = letter ? LETTER_FIELDS[letter] : "literal";
      const found = parts.find((part) => part.type === type);
      return { type, value: letter ? (found?.value ?? "") : text };
    })
  );
}

function datesText(
  tag: string,
  skeleton: string,
  zone: string,
  start: number,
  end: number
): Text {
  // The hour letter of the skeleton says what the locale's own key does, and formats of
  // some languages differ with such a key.
  const { rest, keys } = extension(tag);
  const plain = withKeys(
    rest,
    keys.filter((key) => key[0] !== "hc")
  );
  const { format } = dateFormat(plain, skeleton, zone);
  return formatted(format.formatRangeToParts(start, end));
}

/* Text. */

/** The function that compares by a locale and four rules. */
export function collation(tag: string, ...rules: number[]) {
  const [strength, digits, first, punctuation] = rules;
  const collator = keep(
    `compare ${tag} ${rules}`,
    () =>
      new Intl.Collator(tag, {
        usage: tagPart(tag, "co") === "search" ? "search" : "sort",
        sensitivity: (["base", "accent", "variant", "case"] as const)[strength],
        numeric: digits < 0 ? undefined : digits > 0,
        caseFirst: (["false", "upper", "lower"] as const)[first],
        ignorePunctuation: punctuation < 0 ? undefined : punctuation > 0
      })
  );
  return (left: string, right: string) => Math.sign(collator.compare(left, right));
}

let segmented:
  | {
      key: string;
      text: string;
      segments: Intl.Segments;
      next: Iterator<Intl.SegmentData>;
      end: number;
    }
  | undefined;

function* each(segments: Intl.Segments) {
  yield* segments;
}

function boundary(tag: string, kind: number, text: string, index: number) {
  const key = `${tag} ${kind}`;
  if (segmented?.key !== key || segmented.text !== text || index < segmented.end) {
    const granularity = BOUNDARIES[kind] as "word";
    const segmenter = keep(
      `segments ${key}`,
      () => new Intl.Segmenter(tag, { granularity })
    );
    const segments = segmenter.segment(text);
    segmented = { key, text, segments, next: each(segments), end: 0 };
  }
  // Most programs ask for one segment after the other. WebKit also finds a wrong one
  // for the first half of a surrogate pair.
  const following = index === segmented.end;
  const found = following
    ? segmented.next.next().value
    : segmented.segments.containing(index);
  if (!found) {
    return undefined;
  }
  const end = found.index + found.segment.length;
  if (following) {
    segmented.end = end;
  }
  return [found.index, end, +!!found.isWordLike];
}

/** In the order of the operations' numbers. 0 gives the host's own formatting object: a
 * program in the C engine cannot hold the browser's. */
const OPERATIONS: ((...operands: any[]) => unknown)[] = [
  () => undefined,
  changedTag,
  tagPart,
  (tag: string, add: number) => {
    const locale = new Intl.Locale(tag);
    return (add ? locale.maximize() : locale.minimize()).toString();
  },
  availableTag,
  defaults,
  (kind: number) => Intl.supportedValuesOf(VALUE_KINDS[kind] as "calendar").slice(),
  (currency: string) =>
    keep(`digits ${currency}`, () =>
      new Intl.NumberFormat("en", { style: "currency", currency }).resolvedOptions()
    ).maximumFractionDigits,
  (zone?: string) =>
    new Intl.DateTimeFormat("en", { timeZone: zone }).resolvedOptions().timeZone,
  numberText,
  datePattern,
  (tag: string, date: number, time: number) =>
    datePattern(tag, `'\u0002=${date},${time}'`),
  skeletonOf,
  dateText,
  datesText,
  (tag: string, kind: number, width: number, items: ArrayLike<string>) =>
    formatted(
      new Intl.ListFormat(tag, {
        type: LIST_KINDS[kind] as "unit",
        style: LONG_SHORT_NARROW[width] as "long"
      }).formatToParts(Array.from(items))
    ),
  (tag: string, width: number, unit: number, amount: number, words: number) =>
    formatted(
      keep(
        `relative ${tag} ${width} ${words}`,
        () =>
          new Intl.RelativeTimeFormat(tag, {
            style: LONG_SHORT_NARROW[width] as "long",
            numeric: words ? "auto" : "always"
          })
      ).formatToParts(amount, RELATIVE_UNITS[unit] as "year")
    ),
  (tag: string, kind: number, skeleton: string, value: number, last?: number) => {
    const rules = plural(tag, kind, skeleton);
    return last === undefined
      ? rules.select(Number(value))
      : (rules as any).selectRange(Number(value), Number(last));
  },
  (tag: string, kind: number) => plural(tag, kind).resolvedOptions().pluralCategories,
  (tag: string, kind: number, code: string, width: number, standard: number) =>
    keep(
      `names ${tag} ${kind} ${width} ${standard}`,
      () =>
        new Intl.DisplayNames(tag, {
          type: NAME_KINDS[kind] as "region",
          style: LONG_SHORT_NARROW[width] as "long",
          languageDisplay: standard ? "standard" : "dialect",
          fallback: "none"
        })
    ).of(kind === 5 ? NAME_FIELDS[Number(code)] : code),
  (tag: string, left: string, right: string, ...rules: number[]) =>
    collation(tag, ...rules)(left, right),
  boundary,
  (form: number, text: string) => text.normalize(FORMS[form])
];

export function localeData(operation: number, operands: readonly unknown[]): unknown {
  try {
    return OPERATIONS[operation](...operands);
  } catch (error) {
    if (error instanceof RangeError) {
      return undefined;
    }
    throw error;
  }
}
