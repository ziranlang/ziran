import type { browserProbes } from "./browser.ts";
// Chromium can create these events on an opaque origin via Document.createEvent.
// Use the resulting native constructor to test the dictionaries without sensor access.
export function sensorEvents({ run }: ReturnType<typeof browserProbes>) {
  for (const [name, type, values] of [
    [
      "DeviceMotionEvent",
      "devicemotion",
      {
        acceleration: "{x:1.5,y:-2,z:3}",
        accelerationIncludingGravity: "{x:-7,y:8,z:9.8}",
        rotationRate: "{alpha:10,beta:-20,gamma:30}",
        interval: "16.5"
      }
    ],
    [
      "DeviceOrientationEvent",
      "deviceorientation",
      { alpha: "315", beta: "-33.5", gamma: "45", absolute: "true" }
    ]
  ] as const) {
    const start = `const seed=document.createEvent('${name}') as ${name};const C=seed.constructor as typeof ${name};`;
    const create = `const e=new C('${type}',init);`;
    const setup =
      start +
      `const init:${name}Init={${Object.entries(values)
        .map(([k, v]) => `${k}:${v}`)
        .join(",")}};` +
      create;
    run(
      name,
      setup +
        `const target=new EventTarget();target.addEventListener(e.type,event=>print(event===e,event instanceof C,event.type,event.isTrusted));target.dispatchEvent(e);`
    );
    run(
      name + ".prototype",
      setup +
        `print(Object.getPrototypeOf(e)===C.prototype,Object.getPrototypeOf(seed)===C.prototype,e instanceof Event);`
    );
    for (const [key, value] of Object.entries(values)) {
      const projection =
        key === "rotationRate"
          ? "alpha beta gamma"
          : key.startsWith("acceleration")
            ? "x y z"
            : "";
      const read = projection
        ? projection
            .split(" ")
            .map((k) => `e.${key}!.${k}`)
            .join(",")
        : `e.${key}`;
      run(name + "." + key, setup + `print(seed.${key},${read});`);
      run(
        name + "Init." + key,
        start +
          `let count=0;const init:${name}Init={get ${key}(){count++;return ${value};}};` +
          create +
          `print(count,${read});`
      );
    }
    if (name === "DeviceMotionEvent") {
      for (const [field, part, keys] of [
        ["acceleration", "Acceleration", "x y z"],
        ["rotationRate", "RotationRate", "alpha beta gamma"]
      ]) {
        for (const key of keys.split(" ")) {
          const nested = name + part;
          run(
            nested + "." + key,
            setup + `const v:${nested}=e.${field}!;print(v.${key},v===e.${field});`
          );
          run(
            nested + "Init." + key,
            start +
              `let count=0;const v:${nested}Init={get ${key}(){count++;return -2.75;}};const init:${name}Init={${field}:v};` +
              create +
              `print(count,e.${field}!.${key});`
          );
        }
      }
    }
  }
}
