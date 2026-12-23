// new with a constructor whose type is any: a function that names its receiver.
import { print } from "ziran";

function Point(this: any, x: number) {
  this.x = x;
}
Point.prototype.next = function (this: any) {
  return this.x + 1;
};

export function main() {
  const point: any = Point;
  const made = new point(3);
  print(made.x, made.next(), made instanceof point, made.constructor === point);
  const inline: any = function (this: any) {
    this.y = 2;
  };
  print(new inline().y);
  const arrow: any = () => 1;
  try {
    new arrow();
  } catch (error) {
    print(error instanceof TypeError);
  }
}
