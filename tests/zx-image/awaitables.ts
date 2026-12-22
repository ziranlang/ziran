import { print } from "ziran";
import {
  member,
  nameFinish,
  open,
  order,
  settle,
  start
} from "./awaitables.c";

/* An async function waits for what C makes, and C names who settles it. */
async function waits(name: string, awaitable: any) {
  try {
    print(name, await awaitable);
  } catch (error) {
    print(name, "failed", error);
  }
}

async function finished(value: string) {
  nameFinish();
  return value;
}

async function broken() {
  nameFinish();
  throw "its own error";
}

export async function main() {
  const first = start();
  const later: any = open();
  waits("value", later);
  waits("body", finished("result"));
  waits("broken", broken());
  print("main waits", member(later) === undefined);
  await waits("first", first);
  print(settle(later, "arrived", 0), settle(later, "again", 1));
  const last: any = open();
  waits("last", last);
  settle(last, "refused", 1);
  await null;
  await null;
  print(order.join(", "));
}
