import { print } from "ziran";

export function main() {
  const host: HTMLDivElement = document.createElement("div");
  host.innerHTML = "<span>one</span><input><span>two</span>";
  document.body.append(host);
  const spans: NodeList = document.querySelectorAll("div > span");
  print(spans instanceof NodeList && spans.length === 2);
  print(document.querySelectorAll("div > span").item(0) === spans[0]);
  print(spans.item(2) === null && spans.item(1) instanceof HTMLSpanElement);
  const walker: TreeWalker = document.createTreeWalker(host, NodeFilter.SHOW_ELEMENT);
  print(walker instanceof TreeWalker && walker.nextNode() === spans[0]);
  print(walker.nextNode() instanceof HTMLInputElement);
  const iter: NodeIterator = document.createNodeIterator(host, NodeFilter.SHOW_TEXT);
  print(iter instanceof NodeIterator && iter.nextNode()?.nodeValue === "one");
  print(iter.nextNode()?.nodeValue === "two" && iter.nextNode() === null);
  const inputs: NodeListOf<HTMLInputElement> = document.querySelectorAll("input");
  print(inputs.item(0) === host.children[1]);
  const names: string[] = [];
  spans.forEach((span, i, list) => names.push(i + ":" + (span === list.item(i))));
  print(names.join(","));
  print(Array.from(spans).length);
  for (const span of spans) {
    print(span.textContent);
  }
  host.remove();
}
