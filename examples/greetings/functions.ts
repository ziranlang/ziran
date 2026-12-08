export function twice(value: number): number {
  return value * 2;
}

export function greet(name: string): string {
  return `Hello, ${name}!`;
}

export function describe(name: string, value: number): string {
  return `${greet(name)} ${twice(value)}`;
}
