// tests/ui/react_row_keys.py: a list that gets 2000 rows, and how often it asks for the key of one.
import { memo, useCallback, useState } from "../../modules/react/index.c";
import { AppRegistry, FlatList, View } from "../../modules/react/native.c";
let keys = 0,
  rows = 0;
const Row = memo(function Row({ index }: { index: number }) {
  rows++;
  return (
    <View
      style={{
        height: 40 + (index % 3),
        backgroundColor: index % 2 ? "#0000ff" : "#000080"
      }}
    />
  );
});
function App() {
  const [count, setCount] = useState<number>(33);
  const row = useCallback(({ index }: { index: number }) => <Row index={index} />, []);
  const data = Array.from({ length: count }, (_, i) => i);
  if (count === 33)
    setTimeout(() => {
      keys = 0;
      rows = 0;
      setCount(2000);
    }, 2500);
  return (
    <FlatList
      data={data}
      keyExtractor={(r: number) => {
        keys++;
        return "row" + r;
      }}
      renderItem={row}
      initialNumToRender={33}
      maxToRenderPerBatch={8}
    />
  );
}
AppRegistry.registerComponent("Keys", () => App);
setTimeout(() => console.log("rows " + rows + " keys " + keys), 7000);
