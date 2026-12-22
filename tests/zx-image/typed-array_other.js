// A file that only calls the methods; the one that makes the arrays links them.
export function changed(view) {
  return [
    view.slice("1").length,
    view.with(0, "7")[0],
    view.map((x) => x * 2).join("-")
  ];
}
