import { useState } from "ziran/react";
export default function Counter() {
  const [count, setCount] = useState(0);
  return (
    <window title="Counter" width={320} height={200}>
      <button onClick={() => setCount(count + 1)}>Count: {count}</button>
    </window>
  );
}
