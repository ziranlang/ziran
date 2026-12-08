// Substitute the integer placeholders used by translated count labels.
export function filled(template: string, first: number, second = 0): string {
  let at = template.indexOf("%d");
  if (at >= 0) {
    template = template.slice(0, at) + first + template.slice(at + 2);
  }
  at = template.indexOf("%d");
  return at < 0 ? template : template.slice(0, at) + second + template.slice(at + 2);
}
