import type { Probe } from "../components/run.ts";
import inventory from "./inventory.json" with { type: "json" };

// Read the whole map, including slot names, values and enumeration order.
// Never derive the expected values from the implementation under test.
export function expression(
  feature: string,
  value: string,
  setup = "",
  materialImports: string[] = []
): Probe {
  return {
    feature,
    id: `material-${feature}`,
    materialImports,
    source: `function App(){${setup} return <span id="probe">{${value}}</span>;}`,
    expected: []
  };
}

export const classes: Probe[] = [];
for (const { id } of inventory.features) {
  if (/^get.*UtilityClass(es)?$/.test(id)) {
    classes.push(
      expression(
        id,
        `[${id}("root"),${id}("focusVisible"),${id}("customSlot"),${id}("disabled")].join("/")`
      )
    );
  } else if (
    /^[a-z].*Classes$/.test(id) &&
    id !== "generateUtilityClasses" &&
    id !== "unstable_composeClasses"
  ) {
    classes.push(expression(id, `JSON.stringify(${id})`));
  }
}
classes.push(
  expression(
    "generateUtilityClass",
    `[generateUtilityClass("AcmeWidget","custom"),generateUtilityClass("AcmeWidget","selected","App")].join("/")`
  ),
  expression(
    "generateUtilityClasses",
    `JSON.stringify(generateUtilityClasses("Card",["header","focused","footer","header"],"App"))`
  )
);
classes.push(
  expression(
    "unstable_ClassNameGenerator",
    `(() => {unstable_ClassNameGenerator.configure((name:string)=>"demo-"+name);const values=[getButtonUtilityClass("root"),getButtonUtilityClass("disabled"),generateUtilityClass("Card","body"),buttonClasses.root];unstable_ClassNameGenerator.configure((name:string)=>name);return [...values,getButtonUtilityClass("root")].join("/");})()`,
    "",
    ["getButtonUtilityClass", "generateUtilityClass", "buttonClasses"]
  )
);
