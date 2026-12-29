const fabric = require("./fabric.cjs");
module.exports = (tag, key, id) => {
  const host = fabric.roots
    .get(tag)
    .node.children[0].children.find((node) => node.props.nativeID === id);
  if (!host) throw Error(`Missing ${id}`);
  const value = host.props[key];
  if (key.endsWith("Color") || key === "color")
    return typeof value === "number" ? value >>> 0 : undefined;
  if (key === "transform" && Array.isArray(value))
    return value
      .map((item) => {
        const [key, v] = Object.entries(item)[0];
        return `${key}(${v}${key.startsWith("translate") ? "px" : ""})`;
      })
      .join(" ");
  if (key === "fontVariant" && Array.isArray(value)) return value.join(" ");
  return value;
};
