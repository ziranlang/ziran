// Local times from before there were time zones, whose offsets have seconds.
for (const year of [1, 1900, 1930, 1960, 2001]) {
  const day = new Date(NaN);
  day.setFullYear(year);
  console.log(
    day.getTime(),
    day.getFullYear(),
    day.getSeconds(),
    day.getTimezoneOffset()
  );
}
console.log(
  new Date(1900, 0, 1, 12).toString().split(" (")[0],
  new Date(-1e13).getHours()
);
