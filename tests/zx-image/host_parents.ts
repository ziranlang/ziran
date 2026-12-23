// The window and its location have the prototypes of their classes.
import { print } from "ziran";

export function main() {
  const place: any = location;
  const names: string[] = [];
  for (let at = Object.getPrototypeOf(place); at; at = Object.getPrototypeOf(at)) {
    names.push(at.constructor.name);
  }
  print(names.join());
  print(
    Reflect.getPrototypeOf(location) === Location.prototype,
    Object.getPrototypeOf(window) === Window.prototype,
    place.constructor === Location
  );
  print(
    location instanceof Location,
    window instanceof Window,
    place instanceof Window,
    ({} as any) instanceof Location
  );
  print(Reflect.ownKeys(location).includes("constructor"));
}
