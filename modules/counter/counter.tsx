import { useData } from "tao";
import { twice } from "ziranlang/math.ao";

export function Counter() {
  const [count, setCount] = useData("count", 2);
  const double = () => {
    setCount(twice(count));
  };
  return <button onClick={double}>Count: {count}</button>;
}

export default <window title="Counter" w={320} h={100}><Counter id="counter" /></window>;
