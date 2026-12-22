import { print } from "ziran";
import * as m from "./package.c";
import { count } from "./package.c";

export function main() {
  const c = m.counter(1.0);
  const alias = m.count,
    group = m.Group.count;
  for (const line of [
    m.count(2.5, 3),
    count(2.5, 3),
    alias(2.5, 3),
    m.Group.count(2.5, 3),
    group(2.5, 3),
    m.Group.deep.count(2.5, 3),
    m.Counter.count(2.5, 3),
    c.count(2.5, 3),
    m.count(),
    c.count()
  ]) {
    print(line);
  }
}
