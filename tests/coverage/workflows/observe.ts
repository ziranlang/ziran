import type { Page } from "playwright-core";
import { settle } from "../components/browser.ts";
import type { App } from "./apps.ts";

export type Journey = {
  id: string;
  app: App;
  run: (actions: ReturnType<typeof driver>) => Promise<void>;
};

// Keep assertions about the upstream app separate from the measured trace.
// A stale assumption or broken reference can never give Ziran a pass.
export type Trace = { label: string; observed: string; expected: string }[];

export function driver(page: Page, trace: Trace) {
  function record(label: string, observed: string, expected: string) {
    trace.push({ label, observed, expected });
  }
  async function click(selector: string) {
    await page.locator(selector).click();
    await settle(page);
  }
  async function key(key: string) {
    await page.keyboard.press(key);
    await settle(page);
  }
  async function fill(selector: string, value: string) {
    await page.locator(selector).fill(value);
    await settle(page);
  }
  async function text(selector: string) {
    return (await page.locator(selector).innerText()).trim().replace(/\s+/g, " ");
  }
  async function description(selector: string) {
    return page.locator(selector).evaluate((field) => {
      const ids = field.getAttribute("aria-describedby")?.split(/\s+/) ?? [];
      return ids.map((id) => document.getElementById(id)?.innerText.trim()).join(" ");
    });
  }
  async function dismissed() {
    await page.locator('[role="dialog"]').waitFor({ state: "detached" });
    await settle(page);
  }
  async function focus() {
    return page.evaluate(
      () => document.activeElement?.id || document.activeElement?.tagName || "none"
    );
  }
  // Query Chromium's computed accessibility tree. Ignored nodes, generated
  // ids and framework-specific layout containers are outside this comparison.
  async function tree(roles: string[], properties: string[] = []) {
    const session = await page.context().newCDPSession(page);
    try {
      const { nodes } = await session.send("Accessibility.getFullAXTree");
      // CDP transmits nodes breadth first. Follow the exposed child order so
      // a nested heading is compared at its actual position in reading order.
      const byId = new Map(nodes.map((node) => [node.nodeId, node]));
      const ordered: typeof nodes = [];
      function visit(node: (typeof nodes)[number]) {
        ordered.push(node);
        for (const id of node.childIds ?? []) {
          const child = byId.get(id);
          if (child) {
            visit(child);
          }
        }
      }
      visit(nodes[0]);
      return ordered
        .filter((node) => !node.ignored && roles.includes(node.role?.value))
        .map((node) => {
          const fields = [node.role?.value, node.name?.value];
          for (const property of properties) {
            const value =
              property === "description"
                ? node.description?.value
                : property === "value"
                  ? node.value?.value
                  : node.properties?.find((item) => item.name === property)?.value
                      .value;
            if (value !== undefined) {
              fields.push(`${property}=${value}`);
            }
          }
          return fields.filter(Boolean).join(" ");
        })
        .join(" | ");
    } finally {
      await session.detach();
    }
  }
  return { page, record, click, key, fill, text, description, dismissed, focus, tree };
}
