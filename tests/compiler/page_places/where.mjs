// What libraries do: ask for the page, then use it.
export const shows = typeof window !== "undefined" && typeof document !== "undefined";

export function where() {
  if (!shows) {
    let missing = "";
    try {
      window.title;
    } catch (error) {
      missing = error.name + " " + error.message;
    }
    return ["console", typeof self, typeof HTMLElement, missing].join(", ");
  }
  window.addEventListener("ping", () => (window.heard = "heard"));
  window.dispatchEvent(new Event("ping"));
  document.title = "shown";
  return ["page", typeof self, typeof HTMLElement, window.heard, document.title].join(
    ", "
  );
}
