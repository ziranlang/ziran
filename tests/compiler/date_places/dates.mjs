// Prints dates on a computer with or without a language library.
const winter = new Date(1706933106000);
const summer = new Date(1720000000000);
function show(name, text) {
  try {
    console.log(name, text());
  } catch (error) {
    console.log(name, error.name + ":", error.message);
  }
}
show("own", () => String(winter).slice(0, 33));
show("none", () => winter.toLocaleString());
show("en", () => winter.toLocaleDateString("en"));
show("GB", () => winter.toLocaleString("en-GB"));
show("de", () => winter.toLocaleDateString("de"));
show("UTC", () => winter.toLocaleString("en-US", { timeZone: "UTC" }));
for (const day of [winter, summer]) {
  for (const timeZone of ["America/New_York", "Asia/Kolkata", "Australia/Sydney"]) {
    show(timeZone, () => day.toLocaleString("en-GB", { timeZone }));
  }
}
show("offset", () => winter.toLocaleString("en-US", { timeZone: "+05:30" }));
show("before 1900", () =>
  new Date(-3e12).toLocaleDateString("de-DE", { timeZone: "UTC" })
);
show("nowhere", () => winter.toLocaleString("en-US", { timeZone: "Nowhere/City" }));
show("invalid", () => new Date(NaN).toLocaleString("fr-FR", { timeZone: "UTC" }));
show("fr", () => winter.toLocaleDateString("fr-FR", { timeZone: "UTC" }));
show("Intl", () =>
  new Intl.DateTimeFormat("fr-FR", { timeZone: "UTC" }).format(winter)
);
console.log("ended");
