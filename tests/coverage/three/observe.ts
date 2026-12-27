export function observe(output: string) {
  const values: Record<string, unknown> = {};
  for (const line of output.trim().split("\n")) {
    const batch = JSON.parse(line);
    if (
      !batch ||
      typeof batch !== "object" ||
      Array.isArray(batch) ||
      !Object.keys(batch).length
    ) {
      throw Error("Expected a nonempty Three.js observation object");
    }
    for (const [name, value] of Object.entries(batch)) {
      if (Object.hasOwn(values, name)) {
        throw Error(`Duplicate Three.js observation: ${name}`);
      }
      values[name] = value;
    }
  }
  return values;
}
