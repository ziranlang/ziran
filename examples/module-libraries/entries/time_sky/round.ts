// Compare estimated positions at calendar precision across all frontends.
export function rounded(value: number, scale: number): number {
  return Math.round(value * scale);
}
