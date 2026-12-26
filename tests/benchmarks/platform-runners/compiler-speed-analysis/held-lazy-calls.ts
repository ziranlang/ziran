function invoke(write: () => void) {
  write();
}

function identity<T>(value: T): T {
  return value;
}

function suffix(value: number | string) {
  return value + "!";
}

function test() {
  let value: number | string;
  value = 1;
  invoke(() => {
    value = "v";
  });
  const item = { value };
  const copy = { ...item };
  console.log(identity(value) + 2);
  console.log(suffix(value));
  console.log([copy.value].map((x) => x + 2)[0]);
  console.log([value].map(() => "fixed")[0]);
}

test();
