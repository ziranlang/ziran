// New fields of records while their parents change. Each function runs long enough for
// the runner to remember which keys no parent has.
function fill(rounds) {
  let last;
  for (let i = 0; i < rounds; i++) {
    last = {};
    last.first = i;
    last.second = i * 2;
  }
  return last;
}

class Point {
  constructor(x) {
    this.x = x;
    this.mark = x + 1;
  }
}

function points(rounds) {
  let last;
  for (let i = 0; i < rounds; i++) {
    last = new Point(i);
  }
  return last;
}

const show = (value) => console.log(JSON.stringify(value), Object.keys(value).join());
show(fill(500));
show(points(500));

// A setter on the parent of all records takes the next write.
let taken = 0;
Object.defineProperty(Object.prototype, "second", {
  configurable: true,
  set(value) {
    taken += value;
  }
});
show(fill(3));
console.log(taken);
delete Object.prototype.second;
show(fill(3));

// A key that cannot be written there cannot be added below.
Object.defineProperty(Object.prototype, "mark", { configurable: true, value: 9 });
try {
  show(points(3));
} catch (error) {
  console.log(error instanceof TypeError);
}
delete Object.prototype.mark;
show(points(3));

// A setter on the class's own parent.
Object.defineProperty(Point.prototype, "x", {
  configurable: true,
  set(value) {
    taken = value;
  }
});
show(points(5));
console.log(taken);
delete Point.prototype.x;
show(points(5));

// An ordinary value on a parent does not stop a new field.
Object.prototype.first = "parent";
show(fill(2));
delete Object.prototype.first;

// Records without a parent, with another one, and closed ones.
const bare = Object.create(null);
bare.first = 1;
const child = Object.create({
  set first(value) {
    this.kept = value;
  }
});
child.first = 5;
console.log(bare.first, child.kept, Object.keys(child).join());
const closed = Object.preventExtensions({});
try {
  closed.first = 1;
} catch (error) {
  console.log(error instanceof TypeError, Object.keys(closed).length);
}
// Many fields, so that the record gets an index.
const many = {};
for (let i = 0; i < 40; i++) {
  many["key" + i] = i;
}
console.log(Object.keys(many).length, many.key39);
