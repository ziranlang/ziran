export function cell<T>(initial: T): {
  read(): T;
  write(value: T): void;
  close(): void;
};
