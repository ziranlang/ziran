import { print } from "ziran";

const wait = (ms: number) => new Promise<void>((done) => setTimeout(done, ms));

export async function main(): Promise<void> {
  let ticks = 0;
  const interval = setInterval(() => {
    print("tick " + ++ticks);
    if (ticks === 3) {
      clearInterval(interval);
    }
  }, 5);
  const cancelled = setTimeout(() => print("cancelled timer ran"), 10);
  clearTimeout(cancelled);
  print("start");
  await wait(60);
  setTimeout(() => {
    print("first");
    setTimeout((word: string) => print(word), 5, "nested");
    Promise.resolve().then(() => print("microtask"));
  }, 5);
  print("end");
}
