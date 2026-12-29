const fabric = require("./fabric.cjs");
module.exports = (tag, id, resolvesTab) => {
  const find = (node) => {
    if (node.props.testID === id) return node.props;
    for (const child of node.children) {
      const match = find(child);
      if (match) return match;
    }
  };
  const props = find(fabric.roots.get(tag).node);
  if (!props) throw Error(`Missing Fabric host ${id}`);
  const slop = props.hitSlop;
  return {
    ...props,
    id: props.nativeID,
    importantForAccessibility:
      props.importantForAccessibility == null
        ? undefined
        : props.importantForAccessibility === "no-hide-descendants",
    hitSlop: slop && [slop.top, slop.right, slop.bottom, slop.left],
    "aria-hidden": props.importantForAccessibility === "no-hide-descendants",
    tabIndex: resolvesTab
      ? typeof props.focusable === "boolean"
        ? props.focusable
          ? 0
          : -1
        : undefined
      : props.tabIndex
  };
};
