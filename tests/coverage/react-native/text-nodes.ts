import { fails, type Case } from "./case.ts";

// The second child is a Text containing the raw string "hi there". Compare
// relatives by identity so detached or recreated parents cannot pass by tag.
const readings: Record<string, (node: any, parent: any) => any> = {
  childNodes: (node) => Array.from(node.childNodes),
  compareDocumentPosition: (node, parent) => [
    node.compareDocumentPosition(node),
    node.compareDocumentPosition(parent)
  ],
  contains: (node, parent) => [node.contains(node), node.contains(parent)],
  data: (node) => node.data,
  firstChild: (node) => node.firstChild,
  getRootNode: (node, parent) => [
    node.getRootNode()?.nodeName,
    node.getRootNode() === parent.ownerDocument
  ],
  hasChildNodes: (node) => node.hasChildNodes(),
  isConnected: (node) => node.isConnected,
  lastChild: (node) => node.lastChild,
  length: (node) => node.length,
  nextElementSibling: (node) => node.nextElementSibling,
  nextSibling: (node) => node.nextSibling,
  nodeName: (node) => node.nodeName,
  nodeType: (node) => node.nodeType,
  nodeValue: (node) => node.nodeValue,
  ownerDocument: (node, parent) => [
    node.ownerDocument === null,
    node.ownerDocument?.nodeName,
    node.ownerDocument === parent.ownerDocument
  ],
  parentElement: (node, parent) => node.parentElement === parent,
  parentNode: (node, parent) => node.parentNode === parent,
  previousElementSibling: (node) => node.previousElementSibling,
  previousSibling: (node) => node.previousSibling,
  substringData: (node) => [
    node.substringData(3, 2),
    node.substringData(6, 10),
    node.substringData(1, -1),
    node.substringData(8, 1),
    fails(() => node.substringData(-1, 1)),
    fails(() => node.substringData(9, 1))
  ],
  textContent: (node) => node.textContent
};

export const textNodes = (trees: () => any): Case[] =>
  Object.entries(readings).map(([member, read]) => ({
    id: `PublicTextInstance.${member}`,
    covers: [`PublicTextInstance.${member}`],
    run: () => {
      const parent = trees().View.second;
      return read(parent.firstChild, parent);
    }
  }));
