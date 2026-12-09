import { signal } from "ziran";
import "./css.css";

export function Counter() {
  const n = signal(0);
  const inc = () => {
    n.value += 1;
  };
  return (
    <div className="card">
      <p className="title">counter</p>
      <p>count: {n.value}</p>
      <button onClick={inc}>+1</button>
    </div>
  );
}

export default (
  <window title="css" w={260} h={180} bg="#101010">
    <Counter />
  </window>
);
