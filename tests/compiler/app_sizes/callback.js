const a = [3, 1];
a.sort((x, y) => x - y);
console.log(a[0], a.reduce((sum, x) => sum + x, 0));
