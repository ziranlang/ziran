// Which rows a list builds while it glides fast, and when. Its
// background is red: a picture that shows red has an area whose rows are not built.
import { memo, useCallback } from "../../modules/react/index.c";
import {
  AppRegistry,
  FlatList,
  Pressable,
  Text,
  View
} from "../../modules/react/native.c";

const ROWS = Array.from({ length: 600 }, (_, index) => index);

const Tile = memo(function Tile({ index }: { index: number }) {
  return (
    <Pressable
      onPress={() => console.log("press " + index)}
      style={{ flex: 1, margin: 1, backgroundColor: index % 2 ? "#0000ff" : "#000080" }}
    >
      <View style={{ position: "absolute", left: 4, bottom: 4 }}>
        <Text style={{ color: "#ffffff", fontSize: 12 }}>{"tile " + index}</Text>
      </View>
    </Pressable>
  );
});

const Row = memo(function Row({ index }: { index: number }) {
  console.log("row " + index + " " + Date.now());
  return (
    <View style={{ height: 120, flexDirection: "row" }}>
      <Tile index={3 * index} />
      <Tile index={3 * index + 1} />
      <Tile index={3 * index + 2} />
    </View>
  );
});

function App() {
  const row = useCallback(({ index }: { index: number }) => <Row index={index} />, []);
  return (
    <FlatList
      data={ROWS}
      style={{ flex: 1, backgroundColor: "#ff0000" }}
      keyExtractor={(row: number) => "row" + row}
      renderItem={row}
      onScroll={(event: any) =>
        console.log(
          "at " + Math.round(event.nativeEvent.contentOffset.y) + " " + Date.now()
        )
      }
      onContentSizeChange={(_: number, height: number) =>
        console.log("size " + Math.round(height) + " " + Date.now())
      }
      scrollEventThrottle={16}
      maxToRenderPerBatch={8}
      windowSize={7}
      updateCellsBatchingPeriod={16}
    />
  );
}

AppRegistry.registerComponent("QuickSwipe", () => App);
setTimeout(() => console.log("ready"), 2500);
