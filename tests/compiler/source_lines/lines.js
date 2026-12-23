function parse(text) {
  const parts = text.split(",");
  return parts.map((part) => {
    if (part === "bad") {
      throw new TypeError("part " + part);
    }
    return Number(part);
  });
}

console.log(parse("1,2,3").length);
parse("1,bad");
