/* Only writes a Math function as arithmetic. */
export function whole(value: number): boolean {
  return Math.floor(value) === value;
}
export const checked = whole(4);
