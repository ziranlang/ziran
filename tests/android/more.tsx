// tests/ui/react_more.py: a list that gets more rows while it glides near its end. Its background is
// red: a picture that shows red has an area whose rows are not built.
import {
  memo,
  useCallback,
  useLayoutEffect,
  useRef,
  useState
} from "../../modules/react/index.c";
import { AppRegistry, FlatList, View } from "../../modules/react/native.c";

// The list has 40 rows. Once 1950 of their 2400 have been in sight, 200 more arrive 50 ms later:
// the end of the first 40 is about to come into sight.
const PAGE = 40;

const Row = memo(function Row({ index }: { index: number }) {
  const end = Date.now() + 12;
  while (Date.now() < end) {}
  console.log("row " + index + " " + Date.now());
  return (
    <View style={{ height: 60, backgroundColor: index % 2 ? "#0000ff" : "#000080" }} />
  );
});

function App() {
  const [count, setCount] = useState<number>(PAGE);
  const asked = useRef(false);
  const rows = Array.from({ length: count }, (_, index) => index);
  const row = useCallback(({ index }: { index: number }) => <Row index={index} />, []);
  useLayoutEffect(() => {
    console.log("shown " + count);
  }, [count]);
  console.log("draw " + count + " " + Date.now());
  return (
    <FlatList
      data={rows}
      style={{ flex: 1, backgroundColor: "#ff0000" }}
      keyExtractor={(row: number) => "row" + row}
      getItemLayout={(_: any, index: number) => ({
        length: 60,
        offset: 60 * index,
        index
      })}
      renderItem={row}
      ListFooterComponent={<View style={{ height: 60, backgroundColor: "#00ff00" }} />}
      onScroll={(event: any) => {
        const { contentOffset, layoutMeasurement } = event.nativeEvent;
        const y = contentOffset.y;
        console.log("at " + Math.round(y) + " " + Date.now());
        if (y + layoutMeasurement.height > 1950 && !asked.current) {
          asked.current = true;
          setTimeout(() => {
            setCount(6 * PAGE);
          }, 50);
        }
      }}
      scrollEventThrottle={16}
      maxToRenderPerBatch={8}
      windowSize={7}
      updateCellsBatchingPeriod={16}
    />
  );
}

AppRegistry.registerComponent("More", () => App);
setTimeout(() => console.log("ready"), 2500);
