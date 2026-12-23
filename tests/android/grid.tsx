import { useCallback, useRef, useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  FlatList,
  Pressable,
  Text,
  View
} from "../../modules/react/native.c";

/* A grid of 1,000 tiles. After every glide it tells how evenly it moved: the frames that
 * moved the list, the longest pause between two, and how much of the screen was empty. */
const COLUMNS = 3;
const SIZE = 130;
const tiles = Array.from({ length: 1000 }, (_, i) => ({
  id: "tile" + i,
  name: "" + i
}));
let built = 0;

function Tile({ name, chosen, onChoose }: any) {
  built++;
  return (
    <Pressable
      accessibilityRole="button"
      accessibilityLabel={"Tile " + name}
      onPress={() => onChoose(name)}
      style={{ width: SIZE, height: SIZE, padding: 1 }}
    >
      <View
        style={{
          flex: 1,
          backgroundColor: chosen ? "#ff9900" : "#335577",
          overflow: "hidden"
        }}
      >
        <View style={{ position: "absolute", right: 4, bottom: 4 }}>
          <Text style={{ color: "#ffffff", fontSize: 12 }}>{name}</Text>
        </View>
      </View>
    </Pressable>
  );
}

function App() {
  const [chosen, setChosen] = useState("");
  const move = useRef({ frames: 0, last: 0, longest: 0, start: 0, from: 0, place: 0 });
  const over = useRef<any>(null);
  const renderItem = useCallback(
    ({ item }: any) => (
      <Tile name={item.name} chosen={chosen === item.name} onChoose={setChosen} />
    ),
    [chosen]
  );
  const finish = () => {
    const m = move.current;
    console.log(
      `glide frames=${m.frames} longest=${Math.round(m.longest)} ` +
        `time=${Math.round(m.last - m.start)} way=${Math.round(m.place - m.from)} built=${built}`
    );
    m.start = built = 0;
  };
  const scrolled = (event: any) => {
    const m = move.current;
    const now = performance.now();
    const place = event.nativeEvent.contentOffset.y;
    if (!m.start) {
      Object.assign(m, { frames: 0, last: now, longest: 0, start: now, from: m.place });
    }
    m.longest = Math.max(m.longest, now - m.last);
    m.last = now;
    m.place = place;
    m.frames++;
    clearTimeout(over.current);
    over.current = setTimeout(finish, 1000);
  };
  return (
    <FlatList
      data={tiles}
      keyExtractor={(tile: any) => tile.id}
      renderItem={renderItem}
      numColumns={COLUMNS}
      initialNumToRender={8}
      maxToRenderPerBatch={8}
      windowSize={7}
      onScroll={scrolled}
      scrollEventThrottle={1}
      style={{ flex: 1 }}
    />
  );
}

AppRegistry.registerComponent("Grid", () => App);
setTimeout(() => console.log("ready"), 1500);
