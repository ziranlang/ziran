class Shop {
  items: { name: string; price: number }[] = [];
  add(name: string, price: number) {
    this.items.push({ name, price });
  }
  total(limit: number): number {
    let sum = 0;
    for (const item of this.items) {
      sum += item.price;
    }
    if (sum > limit) {
      throw new Error("too much: " + sum);
    }
    return sum;
  }
}

const shop = new Shop();
for (let i = 0; i < 100; i++) {
  shop.add("p" + i, i);
}
console.log(shop.total(10000));
let data: any = JSON.parse("[1, 2]");
function read(at: number) {
  return data[at].name.length;
}
try {
  shop.total(3);
} catch (error) {
  console.log("caught");
}
console.log(
  "x",
  read(5),
);
