// Which rows a list draws again, step by step. tests/ui/react_rows_again.py has the lines
// that React Native 0.88 prints with this page.
import {
  memo,
  useCallback,
  useEffect,
  useMemo,
  useState
} from "../../modules/react/index.c";
import { AppRegistry, FlatList, View } from "../../modules/react/native.c";

let drawn: string[] = [];
const Row = memo(function Row({ item }: { item: number }) {
  drawn.push("R" + item);
  return <View style={{ height: 100 }} />;
});
const key = (item: number) => "k" + item;
const place = (_: any, index: number) => ({ length: 100, offset: 100 * index, index });

function App() {
  const [step, setStep] = useState<number>(0);
  const [first] = useState<number[]>(() => Array.from({ length: 5 }, (_, i) => i));
  const data = useMemo<number[]>(
    () => (step < 2 ? first : step < 4 ? [...first] : [...first, 5, 6]),
    [step < 2, step < 4]
  );
  const same = useCallback(({ item }: { item: number }) => {
    drawn.push("i" + item);
    return <Row item={item} />;
  }, []);
  const render = step === 3 ? ({ item }: { item: number }) => same({ item }) : same;
  useEffect(() => {
    const timer = setTimeout(() => {
      console.log("step " + step + ": " + drawn.join(" "));
      drawn = [];
      if (step < 5) {
        setStep(step + 1);
      } else {
        console.log("ready");
      }
    }, 400);
    return () => clearTimeout(timer);
  }, [step]);
  return (
    <FlatList
      data={data}
      extraData={step === 5}
      renderItem={render}
      keyExtractor={key}
      getItemLayout={place}
      initialNumToRender={10}
    />
  );
}

AppRegistry.registerComponent("Rows", () => App);
