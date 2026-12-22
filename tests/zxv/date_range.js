// Fields far outside their range give NaN or carry over, and never fail.
const values = [
  1e100,
  -1e100,
  2147483648,
  -2147483649,
  1e9,
  Infinity,
  NaN,
  25,
  -13,
  1.9
];
for (const value of values) {
  const parts = [2020, 5, 15, 12, 30, 30, 500];
  const times = parts.map((_, i) =>
    Date.UTC(...parts.map((part, j) => (i === j ? value : part)))
  );
  const date = new Date(0);
  date.setUTCMonth(value);
  console.log(value, times.join(" "), date.getTime());
}
