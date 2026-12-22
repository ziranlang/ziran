// Every call passes object literals: the members are numbers.
function add(p) {
  return p.x + 1;
}
console.log(add({ x: 1 }), add({ x: 2.5 }));
// ---
// One call leaves the member out, so it can be missing.
function add(p) {
  return p.x + 1;
}
console.log(add({ x: 1 }), add({}));
// ---
// A later initializer replaces an earlier one.
function add(p) {
  return p.x + 1;
}
console.log(add({ x: 1, x: "5" }));
// ---
// The object escapes to code that writes a text into it.
function change(o) {
  o.x = "5";
}
function add(p) {
  change(p);
  return p.x + 1;
}
console.log(add({ x: 1 }));
// ---
// The function writes the member itself.
function add(p) {
  p.x = "5";
  return p.x + 1;
}
console.log(add({ x: 1 }));
// ---
// A compound write.
function add(p) {
  p.x += "5";
  return p.x + 1;
}
console.log(add({ x: 1 }));
// ---
// A computed name writes the member.
function add(p, key) {
  p[key] = "5";
  return p.x + 1;
}
console.log(add({ x: 1 }, "x"));
// ---
// A spread brings members from elsewhere.
const other = { x: "5" };
function add(p) {
  return p.x + 1;
}
console.log(add({ ...other }), add({ x: 1 }));
// ---
// The argument is not a literal.
const other = { x: "5" };
function add(p) {
  return p.x + 1;
}
console.log(add(other), add({ x: 1 }));
// ---
// A method of the object changes it.
function add(p) {
  p.change();
  return p.x + 1;
}
console.log(add({ x: 1, change() { this.x = "5"; } }));
// ---
// The arguments object changes the parameter's object.
function add(p) {
  arguments[0].x = "5";
  return p.x + 1;
}
console.log(add({ x: 1 }));
// ---
// The arguments object replaces the parameter.
function add(p) {
  arguments[0] = { x: "5" };
  return p.x + 1;
}
console.log(add({ x: 1 }));
// ---
// A getter computes the member.
function add(p) {
  return p.x + 1;
}
console.log(add({ get x() { return "5"; } }));
// ---
// Deleting the member leaves nothing.
function add(p) {
  delete p.x;
  return p.x + 1;
}
console.log(add({ x: 1 }));
// ---
// An update writes the member.
function add(p) {
  p.x++;
  return p.x + "!";
}
console.log(add({ x: "5" }));
// ---
// Destructuring reads the parameter as a whole.
function add(p) {
  const { x } = p;
  return x + 1 + p.y;
}
console.log(add({ x: "5", y: 2 }));
// ---
// A member every object has comes from Object.prototype.
function show(p) {
  return p.toString() + p.x;
}
console.log(show({ x: 1 }));
// ---
// The function itself escapes as a value.
function add(p) {
  return p.x + 1;
}
const call = add;
console.log(add({ x: 1 }), call({ x: "5" }));
// ---
// A member that holds an object converts with its methods.
function show(p) {
  return "" + p.x;
}
console.log(show({ x: { toString() { return "object"; } } }), show({ x: 2 }));
// ---
// A member feeds a call of the same function.
function add(p, n) {
  return n ? add({ x: p.x + "5" }, n - 1) : p.x + 1;
}
console.log(add({ x: 1 }, 1));
