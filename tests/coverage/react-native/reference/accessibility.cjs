const fabric = require("./fabric.cjs");
module.exports = (tag, id) => {
  const find = (node) => {
    if (node.props.nativeID === id) return node;
    for (const child of node.children) {
      const found = find(child);
      if (found) return found;
    }
  };
  const node = find(fabric.roots.get(tag).node);
  if (!node) throw Error(`Missing accessibility host ${id}`);
  const props = node.props;
  if (id.endsWith("-native")) {
    for (const action of props.accessibilityActions) {
      fabric.send(node.family, "topAccessibilityAction", {
        target: node.family.tag,
        actionName: action.name
      });
    }
  }
  const state = props.accessibilityState,
    value = props.accessibilityValue;
  const labelled = props.accessibilityLabelledBy;
  return {
    ...props,
    "aria-label": props.accessibilityLabel,
    "aria-labelledby": Array.isArray(labelled) ? labelled.join(" ") : labelled,
    "aria-live": props.accessibilityLiveRegion,
    "aria-busy": state.busy,
    "aria-checked": state.checked,
    "aria-disabled": state.disabled,
    "aria-expanded": state.expanded,
    "aria-selected": state.selected,
    "aria-valuemin": value.min,
    "aria-valuemax": value.max,
    "aria-valuenow": value.now,
    "aria-valuetext": value.text
  };
};
