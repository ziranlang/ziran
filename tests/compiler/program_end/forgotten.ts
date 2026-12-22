async function wait(): Promise<void> {
  await new Promise(() => {});
}

export function main(): void {
  wait();
  setTimeout(() => console.log("end"), 1);
  console.log("start");
}
