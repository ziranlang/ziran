class ReturnTarget {
  constructor(target) {
    return target;
  }
}
class Stamp extends ReturnTarget {
  #value = 17;
  static has(target) {
    return #value in target;
  }
}
for (const target of [window, window.location, document.createElement("div"), {}]) {
  try {
    console.log(new Stamp(target) === target, Stamp.has(target));
  } catch (error) {
    console.log(error.name, error instanceof TypeError, Stamp.has(target));
  }
}
