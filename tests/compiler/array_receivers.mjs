// Reflect.set of an array writes to its receiver.
const list = [1, 2];
const other = {};
console.log(Reflect.set(list, 0, 5, other), list.join(), JSON.stringify(other));
console.log(Reflect.set(list, "length", 7, other), list.length, JSON.stringify(other));
console.log(Reflect.set(list, 9, 1, other), list.length, JSON.stringify(other));
console.log(Reflect.set(list, 0, 1, 5), Reflect.set(list, 0, 9, list), list[0]);
console.log(Reflect.set(Object.freeze([1]), 0, 2, {}));
console.log(Reflect.set(Object.freeze([1]), "length", 0, {}));

// A proxy defines what an assignment to it changes.
const calls = [];
const handler = new Proxy(
  {},
  {
    get: (_, trap) => {
      return (target, ...rest) => {
        calls.push(trap + ":" + String(rest[0]));
        return Reflect[trap](target, ...rest);
      };
    }
  }
);
const proxy = new Proxy(list, handler);
proxy[1] = 4;
proxy.length = 1;
proxy[3] = 2;
proxy.name = "list";
console.log(calls.join(" "));
console.log(JSON.stringify(list), list.name);

const child = Object.create(list);
child[0] = 77;
child.length = 3;
console.log(list[0], list.length, Object.keys(child).join());
