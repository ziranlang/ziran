import { useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  FlatList,
  Pressable,
  renderApplication,
  ScrollView,
  Text,
  TextInput,
  View
} from "../../modules/react/native.c";

/* What scroll views do and tell when a finger drags them. gliding.py swipes, and reads
 * the log at the top. */
const rows = Array.from({ length: 60 }, (_, i) => i);
const Box = ({ index }: { index: number }) => (
  <View
    style={{
      height: 70,
      backgroundColor: ["#ff8888", "#88ff88", "#8888ff"][index % 3]
    }}
  />
);
const boxes = rows.map((i) => <Box key={i} index={i} />);

let log: string[] = [];
let show: (text: string) => void = () => {};
const say = (name: string) => (event: any) => {
  if (name === "scroll" && log[log.length - 1] === "scroll") {
    return;
  }
  const { contentOffset, velocity } = event.nativeEvent;
  const sign = velocity ? (velocity.y > 0 ? "+" : velocity.y < 0 ? "-" : "") : "";
  log.push(name === "scroll" ? name : name + sign + Math.round(contentOffset.y));
  if (name === "rest") {
    show(log.join(" "));
  }
};
const events = {
  onScroll: say("scroll"),
  onScrollBeginDrag: say("drag"),
  onScrollEndDrag: say("release"),
  onMomentumScrollBegin: say("glide"),
  onMomentumScrollEnd: say("rest"),
  style: { height: 420 }
};
const list = {
  ...events,
  data: rows,
  renderItem: ({ index }: { index: number }) => <Box index={index} />,
  keyExtractor: (row: number) => "k" + row
};
const field = (
  <TextInput
    accessibilityLabel="field"
    style={{ height: 40, backgroundColor: "#dddddd" }}
    onFocus={() => show("focus")}
    onBlur={() => {
      log.push("blur");
      show(log.join(" "));
    }}
  />
);
const press = (
  <Pressable
    style={{ height: 60, backgroundColor: "#ffcc00" }}
    onPress={() => {
      log.push("press");
      show(log.join(" "));
    }}
  />
);
const pages: Record<string, () => any> = {
  plain: () => <ScrollView {...events}>{boxes}</ScrollView>,
  pages: () => (
    <ScrollView {...events} pagingEnabled>
      {boxes}
    </ScrollView>
  ),
  snap: () => <FlatList {...list} snapToInterval={70} decelerationRate="fast" />,
  one: () => <FlatList {...list} snapToInterval={70} disableIntervalMomentum />,
  places: () => (
    <ScrollView {...events} snapToOffsets={[0, 300, 900, 1000]}>
      {boxes}
    </ScrollView>
  ),
  inverted: () => <FlatList {...list} inverted />,
  locked: () => (
    <ScrollView {...events} scrollEnabled={false}>
      {boxes}
    </ScrollView>
  ),
  never: () => (
    <ScrollView {...events}>
      {field}
      {press}
      {boxes}
    </ScrollView>
  ),
  handled: () => (
    <ScrollView {...events} keyboardShouldPersistTaps="handled">
      {field}
      {press}
      {boxes}
    </ScrollView>
  ),
  always: () => (
    <ScrollView {...events} keyboardShouldPersistTaps="always">
      {field}
      {press}
      {boxes}
    </ScrollView>
  ),
  dismiss: () => (
    <ScrollView
      {...events}
      keyboardShouldPersistTaps="always"
      keyboardDismissMode="on-drag"
    >
      {field}
      {press}
      {boxes}
    </ScrollView>
  )
};

const App = () => {
  const [page, setPage] = useState("plain");
  const [text, setText] = useState("");
  show = setText;
  const names = Object.keys(pages);
  return (
    <View>
      <Text style={{ height: 40, fontSize: 10 }}>{"log: " + text}</Text>
      <Pressable
        style={{ height: 40, backgroundColor: "#cccccc" }}
        onPress={() => {
          log = [];
          setText("");
          setPage(names[(names.indexOf(page) + 1) % names.length]);
        }}
      >
        <Text>{"page: " + page}</Text>
      </Pressable>
      <View key={page}>{pages[page]()}</View>
    </View>
  );
};

AppRegistry.registerComponent("gliding", () => App);
AppRegistry.runApplication("gliding", { rootTag: 1 });

export default () => <window title="Gliding">{renderApplication(1)}</window>;
