import { useState } from "tao";

export interface CounterProps {
  start?: number;
  onChange?: (n: number) => void;
}

export function Counter({ start = 0, onChange }: CounterProps) {
  const [n, setN] = useState(start);
  const inc = () => {
    const next = n + 1;
    setN(next);
    onChange?.(next);
  };
  return (
    <div padding={16}>
      <p color="#fff" font-size={16}>count: {n}</p>
      <button onClick={inc}>+1</button>
    </div>
  );
}

export default (
  <window title="counter" w={220} h={140} bg="#101010">
    <Counter start={0} />
  </window>
);
