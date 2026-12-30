const fabric = require("./fabric.cjs");

// Observe the sources after Image.android.js has resolved src, srcSet and
// headers. Only the native loader supplies the load result to Fabric.
module.exports = (tag, origin, name, variant) => {
  const find = (node) => {
    if (node.props.nativeID === name) return node;
    for (const child of node.children) {
      const target = find(child);
      if (target) return target;
    }
  };
  const target = find(fabric.roots.get(tag).node);
  const { source, headers } = target.props;
  if (source.length !== 1) throw Error(`Expected one resolved source for ${name}`);
  const { uri } = source[0];
  const send = (type, payload) =>
    fabric.send(target.family, type, { target: target.family.tag, ...payload });
  send("topLoadStart", {});
  // ReactImageView.kt allows such a request the disk only, and nothing is there.
  if (source[0].cache === "only-if-cached") {
    send("topError", { error: "" });
    return [];
  }
  if (variant === "error") send("topError", { error: "HTTP 404" });
  else {
    send("topLoad", { source: { uri, width: 4, height: 4 } });
    send("topLoadEnd", {});
  }
  return [
    [
      uri.slice(origin.length),
      headers?.["Access-Control-Allow-Credentials"] ?? "",
      headers?.["Referrer-Policy"] ?? "",
      headers?.["X-Picture"] ?? ""
    ]
  ];
};
