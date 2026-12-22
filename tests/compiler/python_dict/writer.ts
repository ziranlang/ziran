// Writes a Python dictionary from another language, also in compiled loops.
export function put(map: Map<unknown, unknown>, key: unknown, value: unknown): void {
  map.set(key, value);
}

export function drop(map: Map<unknown, unknown>, key: unknown): void {
  map.delete(key);
}

export function wipe(map: Map<unknown, unknown>): void {
  map.clear();
}

export function count(map: Map<string, number>, keys: string[]): void {
  for (const key of keys) map.set(key, (map.get(key) ?? 0) + 1);
}

export function fill(map: Map<number, number>, size: number): void {
  for (let i = 0; i < size; i++) map.set(i, i * 2);
}

export function total(map: Map<string, number>, rounds: number): void {
  for (let i = 0; i < rounds; i++) map.set("total", map.get("total")! + i);
}
