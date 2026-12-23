// A class can extend whatever an expression gives.
class A {}
const mix = (Base) =>
  class extends Base {
    hi() {
      return 1;
    }
  };
class B extends mix(A) {}
const parts = { A };
class C extends parts["A"] {}
console.log(new B().hi(), new B() instanceof A, new C() instanceof A);
