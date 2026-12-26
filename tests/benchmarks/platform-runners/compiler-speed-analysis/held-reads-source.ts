export let value: string | number = 1;

export function change(write: (callback: () => void) => void) {
  write(() => {
    value = "late";
  });
}
