function byte(value: number): string {
  const digits = "0123456789abcdef",
    n = Math.max(0, Math.min(255, Math.floor(value)));
  return digits[Math.floor(n / 16)] + digits[n % 16];
}

export function rgb(red: number, green: number, blue: number): string {
  return "#" + byte(red) + byte(green) + byte(blue);
}
