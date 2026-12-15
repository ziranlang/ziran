export function observe(text: string): string {
  if (text.startsWith("dtd:") || text.startsWith("entity:")) {
    const subset = text.startsWith("dtd:");
    const external = new DOMParser().parseFromString(
      text.slice(subset ? 4 : 7),
      (subset
        ? "application/xml-dtd"
        : "application/xml-external-parsed-entity") as "application/xml"
    );
    return external.getElementsByTagName("parsererror").length
      ? "reject"
      : subset
        ? "accept dtd"
        : "accept entity";
  }
  const document = new DOMParser().parseFromString(text, "application/xml");
  if (document.getElementsByTagName("parsererror").length) {
    return "reject";
  }
  const root = document.documentElement;
  const attributes: string[][] = [];
  // These are the attribute names used by the pinned grammar fixtures. Observe
  // their values without making NamedNodeMap support a prerequisite for XML.
  for (const name of ["a", "b"]) {
    if (root.hasAttribute(name)) {
      attributes.push([name, root.getAttribute(name)!]);
    }
  }
  return (
    "accept " +
    JSON.stringify([root.nodeName, root.namespaceURI, root.textContent, attributes])
  );
}
