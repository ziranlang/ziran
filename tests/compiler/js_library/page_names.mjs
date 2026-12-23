// A console program has no page. Libraries ask by these names where they run.
const page = [];
if (typeof document !== "undefined") page.push("document");
if (typeof window !== "undefined") page.push("window");
if (typeof self !== "undefined") page.push("self");
if (typeof HTMLElement !== "undefined") page.push("HTMLElement");
if (typeof localStorage === "object") page.push("localStorage");
if (typeof getComputedStyle !== "undefined") page.push("getComputedStyle");
console.log(page.length, typeof setTimeout);
try {
  document.title = "none";
} catch (error) {
  console.log(error instanceof ReferenceError);
}
try {
  window.alert(1);
} catch (error) {
  console.log(error instanceof ReferenceError);
}
{
  const document = { title: "own" };
  console.log(document.title);
}
