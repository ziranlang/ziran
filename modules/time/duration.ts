// Compact elapsed time, with whole hours/minutes and a two-digit remainder.
export function durationText(seconds: number): string {
  const value = Math.max(0, Math.floor(seconds)),
    hours = value >= 3600;
  const whole = Math.floor(value / (hours ? 3600 : 60)),
    part = Math.floor(value / (hours ? 60 : 1)) % 60;
  return (
    String(whole) +
    (hours ? "h " : "m ") +
    (part < 10 ? "0" : "") +
    String(part) +
    (hours ? "m" : "s")
  );
}
