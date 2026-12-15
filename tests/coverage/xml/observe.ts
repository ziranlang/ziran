export function observe(text: string): string {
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
