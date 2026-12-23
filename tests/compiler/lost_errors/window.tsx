import { signal } from "ziran";
export const ziran = { id: "org.ziranlang.lost", name: "Lost", version: "0.1.0" };
const n = signal(0);
async function later(where: string) { await null; throw new RangeError("lost " + where); }
later("start");
setTimeout(() => { later("timer"); }, 200);
setInterval(() => console.log("alive"), 500);
const press = () => { n.value += 1; later("click"); };
export default function App() { return <window title="Lost" width={300} height={200}><button onClick={press}>go {n.value}</button></window>; }
