// Use two rules so a parser that accepts both examples cannot pass. A width
// of 3 means neither matched, 91 means the invalid control matched.
export function condition(
  feature: string,
  valid: string,
  invalid: string,
  id = `query-${feature}`
) {
  return [
    id,
    feature,
    `#target{width:3px}@supports ${valid}{#target{width:37px}}` +
      `@supports ${invalid}{#target{width:91px}}`,
    { width: 37 },
    "sheet"
  ] as const;
}

export function declaration(
  feature: string,
  property: string,
  valid: string,
  invalid: string,
  id?: string
) {
  return condition(feature, `(${property}:${valid})`, `(${property}:${invalid})`, id);
}
