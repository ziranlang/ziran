import {
  createComposition,
  composeView,
  disposeComposition
} from "ziran/ui/composition";
import { print } from "ziran";
import { messages } from "./Snackbars.kt";

function texts(node: any): string[] {
  if (typeof node === "string") return [node];
  if (Array.isArray(node)) return node.flatMap(texts);
  return node && node.children ? texts(node.children) : [];
}

export function main() {
  const events: string[] = [];
  let act: (step: number) => void = () => {};
  const root = createComposition(
    (scope: any) =>
      messages(
        scope,
        (event: string) => {
          events.push(event);
        },
        (run: (step: number) => void) => {
          act = run;
        }
      ),
    () => {}
  );
  const view = composeView(root);
  const expect = (shown: string, log: string) => {
    const actual = texts(view()).join();
    if (actual !== shown || events.join() !== log) {
      throw new Error(actual + " | " + events.join());
    }
  };
  expect("shown,blocked", "");
  act(0);
  act(1);
  expect("shown,blocked,First", "");
  act(3);
  expect("shown,blocked,Second", "first done");
  act(2);
  expect("shown,blocked", "first done,second left");
  act(0);
  expect("shown,blocked,First", "first done,second left");
  disposeComposition(root);
  print("Snackbars passed");
}
