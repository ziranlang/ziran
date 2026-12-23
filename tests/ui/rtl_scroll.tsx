import type { ScrollEvent } from "ziran";
import { useEffect, useRef, useState } from "ziran/react";
import {
  AppRegistry,
  FlatList,
  ScrollView,
  View,
  renderApplication,
  type ScrollViewInstance
} from "ziran/react/native";

const colors = ["#ff0000", "#00ff00", "#0000ff"];
const rows: number[] = Array.from({ length: 60 }, (_, index) => index);

/* A box of the page counts down from 0, as in browsers; React Native counts up. */
let direction: "ltr" | "rtl" = "ltr";

function scrolled(event: ScrollEvent): boolean {
  const box = event.currentTarget;
  console.log("page at", box.scrollLeft, "of", box.scrollWidth - box.clientWidth);
  return false;
}

function Screen() {
  const wide = useRef<ScrollViewInstance>(null);
  const [last, setLast] = useState(0);
  useEffect(() => {
    setTimeout(() => wide.current!.scrollTo({ x: 120, animated: false }), 1500);
  }, []);
  return (
    <View style={{ width: 300, height: 200, direction: "rtl" }}>
      <ScrollView
        ref={wide}
        horizontal
        style={{ height: 80, flexGrow: 0 }}
        onScroll={(event) => console.log("at", event.nativeEvent.contentOffset.x)}
      >
        <View style={{ width: 350, height: 60, backgroundColor: "#ffff00" }} />
        <View style={{ width: 350, height: 60, backgroundColor: "#00ffff" }} />
      </ScrollView>
      <FlatList
        horizontal
        data={rows}
        style={{ height: 60, flexGrow: 0 }}
        keyExtractor={(row) => String(row)}
        getItemLayout={(_, index) => ({ length: 50, offset: 50 * index, index })}
        onViewableItemsChanged={({ viewableItems }) => {
          const seen = viewableItems.map((row) => row.index!);
          setLast(seen[seen.length - 1]!);
          console.log("rows", seen[0]!, seen[seen.length - 1]!);
        }}
        renderItem={({ item }) => (
          <View
            style={{
              width: 50,
              height: 60,
              backgroundColor: colors[item % colors.length]
            }}
          />
        )}
      />
      <View style={{ width: last ? 20 : 10, height: 10 }} />
    </View>
  );
}

AppRegistry.registerComponent("rtl", () => Screen);
AppRegistry.runApplication("rtl", { rootTag: 1 });

export default () => (
  <window title="Rtl scroll" w={300} h={260}>
    <div
      dir={direction}
      onClick={() => {
        direction = "rtl";
        console.log("turned");
      }}
      onScroll={scrolled}
      style="height:60px;overflow-x:auto"
    >
      <div style="display:flex;width:700px;height:60px">
        <div style="width:350px;background:#ff00ff" />
        <div style="width:350px;background:#000000" />
      </div>
    </div>
    {renderApplication(1)}
  </window>
);
