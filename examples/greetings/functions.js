export function twice(value) {
  return value * 2;
}

export function greet(name) {
  return `Hello, ${name}!`;
}

export function describe(name, value) {
  return `${greet(name)} ${twice(value)}`;
}
