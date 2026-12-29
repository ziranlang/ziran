// Exercise full scans, direction, nonzero starts and partial final vectors.
const single = new Float32Array(32771);
const wide = new Float64Array(32771);
for (let i = 0; i < single.length; i++) {
  single[i] = i + 0.5;
  wide[i] = i + 0.125;
}
single[32762] = NaN;
wide[32763] = NaN;
let sum = 0;
for (let i = 0; i < 512; i++) {
  sum += single.indexOf(32760.5, i) + wide.indexOf(32766.125, i);
  sum += single.lastIndexOf(3.5, 32770 - i) + wide.lastIndexOf(1.125, 32770 - i);
  if (single.includes(NaN, i) && wide.includes(NaN, i)) {
    sum++;
  }
  sum += single.indexOf(-1) + wide.indexOf(-1);
}
console.log(sum);
