// Every language and option of a date, from the locale data.
const d = new Date(Date.UTC(2024, 1, 3, 4, 5, 6)),
  z = { timeZone: "UTC" };
const t = (f) => {
  try {
    return f();
  } catch (e) {
    return e.name + ": " + e.message;
  }
};
for (const l of [
  undefined,
  "en-US",
  "de-DE",
  "fr-FR",
  "ja-JP",
  "ar-EG",
  "en-US-u-ca-hebrew",
  "xx-YY",
  "zh-CN"
])
  console.log(
    l,
    t(() => d.toLocaleDateString(l, z)),
    "|",
    t(() => d.toLocaleTimeString(l, z)),
    "|",
    t(() => d.toLocaleString(l, z))
  );
for (const o of [
  { year: "numeric", month: "long", day: "numeric" },
  { weekday: "short", month: "short", day: "numeric" },
  { hour: "2-digit", minute: "2-digit" },
  { dateStyle: "medium" },
  { month: "2-digit", day: "2-digit", hour12: false, hour: "numeric" },
  { timeZone: "America/New_York" }
])
  console.log(
    t(() => d.toLocaleString("en-US", { ...z, ...o })),
    "|",
    t(() => d.toLocaleDateString("de-DE", { ...z, ...o })),
    "|",
    t(() => new Intl.DateTimeFormat("en-US", { ...z, ...o }).format(d))
  );
console.log(t(() => d.toLocaleString("no_valid!")));
