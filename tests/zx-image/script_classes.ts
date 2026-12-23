// Classes of a page's script have a prototype that the page sees too.
import { print } from "ziran";

const SCRIPT = `
class Made {
  a = 1;
  #hidden = 5;
  static make() { return new this(); }
  get twice() { return this.a * 2; }
  go() { return this.#hidden; }
}
class Next extends Made {
  b = 2;
  go() { return super.go() + 1; }
}
window.Made = Made;
window.made = Made.make();
window.next = new Next();
window.inside = Object.getPrototypeOf(window.made) === Made.prototype;`;

export function main() {
  const page: any = window;
  const script = document.createElement("script");
  script.textContent = SCRIPT;
  document.body.append(script);
  const { Made, made, next, inside } = page;
  print(inside, Object.getPrototypeOf(made) === Made.prototype);
  print(made.constructor.name, made.constructor === Made, made instanceof Made);
  print(made.twice, made.go(), Object.keys(made).join());
  print(
    next.constructor.name,
    next.go(),
    next instanceof Made,
    Object.keys(next).join()
  );
  Made.prototype.go = () => 9;
  print(made.go(), next.go());
}
