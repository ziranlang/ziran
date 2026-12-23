// eval gives the value of the last expression statement that ran.
function local() {
  let k = 4;
  return eval("if (k) k * 2; else 1");
}
console.log(local());
console.log("try { 1 } catch (e) {}", (0, eval)("try { 1 } catch (e) {}"));
console.log("if (true) 5", (0, eval)("if (true) 5"));
console.log("{ 7 }", (0, eval)("{ 7 }"));
console.log("for (var i=0;i<3;i++) i;", (0, eval)("for (var i=0;i<3;i++) i;"));
console.log("switch(1){case 1: 9}", (0, eval)("switch(1){case 1: 9}"));
console.log("1; var a = 2;", (0, eval)("1; var a = 2;"));
console.log(
  "try { throw 1 } catch (e) { 3 } finally { 4 }",
  (0, eval)("try { throw 1 } catch (e) { 3 } finally { 4 }")
);
console.log("do { 6 } while(false)", (0, eval)("do { 6 } while(false)"));
console.log("a: { 8; break a; }", (0, eval)("a: { 8; break a; }"));
console.log("2; {}", (0, eval)("2; {}"));
console.log("1; if (false) 3;", (0, eval)("1; if (false) 3;"));
console.log("3; function f(){}", (0, eval)("3; function f(){}"));
console.log("var j; for (j=0;j<2;j++) { }", (0, eval)("var j; for (j=0;j<2;j++) { }"));
console.log(
  "for (const x of [1,2]) { x * 3; }",
  (0, eval)("for (const x of [1,2]) { x * 3; }")
);
console.log("for (const x in {q:1}) x;", (0, eval)("for (const x in {q:1}) x;"));
console.log(
  "var n=0; while (n<3) { n++; if (n==2) 'two'; }",
  (0, eval)("var n=0; while (n<3) { n++; if (n==2) 'two'; }")
);
console.log("1; ;", (0, eval)("1; ;"));
console.log("5; class K { m() { 6; } }", (0, eval)("5; class K { m() { 6; } }"));
console.log(
  "if (1) (() => { 9; })(); else 2",
  (0, eval)("if (1) (() => { 9; })(); else 2")
);
console.log(
  "1; do { 2; continue; } while(false)",
  (0, eval)("1; do { 2; continue; } while(false)")
);
console.log("b: 4", (0, eval)("b: 4"));
console.log(
  "let z = 1; { let y = z + 1; y; } const w = 3;",
  (0, eval)("let z = 1; { let y = z + 1; y; } const w = 3;")
);
console.log("var x2 = 1;", (0, eval)("var x2 = 1;"));
