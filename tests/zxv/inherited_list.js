// An object whose parent is a list has the list's methods.
const list = Object.create([1, 2, 3]);
let seen = "";
list.forEach((item, index) => {
  seen += `${index}:${item} `;
});
console.log(seen);
console.log(list.map((item) => item * 2).join(), list.reduce((a, b) => a + b, 0));
console.log(list.indexOf(2), list.join("-"), list.slice(1).join(), list.concat([9]).length);
list.push(4);
console.log(list.length, list[3]);

function Old() {}
Old.prototype = [7, 8];
console.log(new Old().map((item) => item + 1).join());

console.log(Object.prototype.hasOwnProperty.call(Number.prototype, "toLocaleString"));
