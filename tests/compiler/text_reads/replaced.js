function f(s) { let o = ""; for (let i = 0; i < 3; i++) o += s.charCodeAt(i) + s.charAt(i) + s.at(i) + ","; return o; }
console.log(f("abc")); const old = String.prototype.charCodeAt;
String.prototype.charCodeAt = function (i) { return "P" + i; }; console.log(f("abc"));
String.prototype.charCodeAt = old; console.log(f("abc"));
Object.defineProperty(String.prototype, "at", { value: () => "D", configurable: true, writable: true }); console.log(f("abc"));
delete String.prototype.charAt; try { console.log(f("abc")); } catch (e) { console.log(e.constructor.name); }
String.prototype.charAt = () => "N"; console.log(f("abc")); Object.setPrototypeOf(String.prototype, { q: 1 }); console.log(f("abc"), "x".q);
