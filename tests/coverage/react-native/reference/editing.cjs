const fabric = require("./fabric.cjs");
module.exports = (tag, id, name) => {
  const find = (node) => {
    if (node.props.nativeID === id) return node.family;
    for (const child of node.children) {
      const target = find(child);
      if (target) return target;
    }
  };
  const target = find(fabric.roots.get(tag).node);
  const send = (type, data) =>
    fabric.send(target, "top" + type, { target: target.tag, ...data });
  if (name === "TextInput") {
    send("KeyPress", { key: "z" });
    send("Change", { text: "quiz", eventCount: 1 });
    send("SelectionChange", { selection: { start: 1, end: 4 } });
    send("KeyPress", { key: "Enter" });
    send("SubmitEditing", { text: "quiz" });
    send("Blur", { text: "quiz" });
    send("EndEditing", { text: "quiz" });
  } else if (name === "Switch") {
    send("Change", { value: true });
  } else {
    // ScrollEvent.kt always has these two.
    const motion = {
      contentInset: { top: 0, bottom: 0, left: 0, right: 0 },
      responderIgnoreScroll: true,
      contentSize: { width: 360, height: 800 },
      layoutMeasurement: { width: 180, height: 190 },
      contentOffset: { x: 5, y: 14 }
    };
    const velocity = { x: 3, y: 7 };
    send("ScrollBeginDrag", { ...motion, velocity });
    motion.contentOffset = { x: 5, y: 40 };
    send("Scroll", motion);
    send("ScrollEndDrag", { ...motion, velocity: { x: -3, y: -7 } });
    send("MomentumScrollBegin", { ...motion, velocity });
    send("MomentumScrollEnd", { ...motion, velocity });
  }
};
