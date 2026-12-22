export function cartridge(): {
  start(): void;
  update(): void;
  frames(): number;
  pixel(x: number, y: number): number;
  completed(): Promise<string>;
};
