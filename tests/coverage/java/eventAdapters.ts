import fs from "node:fs";
import type { Case } from "./cases.ts";
import { eventArguments } from "./multicast.ts";

export const eventAdapters: Case[] = [];
const events = "java.awt.event.";
const signatures: string[] = JSON.parse(
  fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
).features.map((feature: { name: string }) => feature.name);
const imports = new Set<string>();
let classes = "";

function check(api: string, setup: string, expression: string) {
  eventAdapters.push({
    id: "event-adapter-" + api,
    api,
    setup,
    expression,
    batch: true,
    section: ""
  });
}
// Override only the first method. The remaining methods must leave the
// recorded event untouched, including callbacks on the secondary interfaces.
for (const api of signatures.filter((name) =>
  /^java\.awt\.event\.\w+Adapter\.\w+Adapter\(\)$/.test(name)
)) {
  const owner = api.split("(")[0].split(".").slice(0, -1).join(".");
  const base = owner.slice(events.length);
  imports.add(base);
  const callbacks = signatures.filter((s) => s.startsWith(owner + ".") && s !== api);
  const client = "Observe" + base;
  for (const [index, s] of callbacks.entries()) {
    const member = s.slice(owner.length + 1);
    const [method, arg] = member.slice(0, -1).split("(");
    const event = arg.slice(events.length);
    const contract = signatures
      .find((v) => v.startsWith(events) && v.endsWith("Listener." + member))
      ?.slice(events.length, -member.length - 1);
    if (!contract || (!(event in eventArguments) && event !== "WindowEvent")) {
      throw Error(s);
    }
    imports.add(contract);
    imports.add(event);
    const value =
      event === "WindowEvent" ? "null" : `new ${event}(${eventArguments[event]})`;
    const setup = `var a=new ${client}();${contract} target=a;${event} e=${value};`;
    if (index === 0) {
      classes += `class ${client} extends ${base} {int calls=0;Object last;${client}(){super();}public void ${method}(${event} e){super.${method}(e);calls++;last=e;}}\n`;
      check(
        api,
        setup + `target.${method}(e);var other=new ${client}();`,
        'a.calls+"/"+other.calls+"/"+(a.last==e)+"/"+(a!=other)'
      );
    }
    const observed =
      event === "WindowEvent" ? "(a.last==null)" : '(a.last==e)+"/"+e.getID()';
    check(
      s,
      setup +
        `target.${method}(e);target.${method}(e);var listeners=AWTEventMulticaster.getListeners(a,${contract}.class);`,
      `a.calls+"/"+${observed}+"/"+listeners.length+"/"+(listeners[0]==a)`
    );
  }
}
const declarations =
  "import java.awt.AWTEventMulticaster;" +
  [...imports].map((type) => `import ${events}${type};`).join("\n") +
  "\n" +
  classes;
for (const test of eventAdapters) {
  test.declarations = declarations;
}
