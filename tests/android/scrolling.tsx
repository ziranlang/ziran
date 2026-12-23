import { useRef, useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  FlatList,
  PanResponder,
  Pressable,
  renderApplication,
  ScrollView,
  SectionList,
  Text,
  View
} from "../../modules/react/native.c";

/* Lists in lists, lists that move by command, and what takes the finger. scrolling.py
 * swipes, and reads the log at the top and the rows on the screen. */
let log: string[] = [];
let show: (text: string) => void = () => {};
const note = (text: string) => {
  log.push(text);
  show(log.join(" "));
};
/* Tells where NAME ends up, and what it told on the way. */
const events = (name: string, across = false) => ({
  onScrollBeginDrag: () => note(name + ":drag"),
  onMomentumScrollBegin: () => note(name + ":glide"),
  onMomentumScrollEnd: (event: any) => {
    const { x, y } = event.nativeEvent.contentOffset;
    note(name + ":rest" + Math.round(across ? x : y));
  }
});
const rows = (count: number) => Array.from({ length: count }, (_, i) => i);
const colors = ["#ff8888", "#88ff88", "#8888ff"];
const Row = ({ index, height = 70 }: { index: number; height?: number }) => (
  <Text style={{ height, backgroundColor: colors[index % 3] }}>{"row " + index}</Text>
);
const Shelf = ({ index }: { index: number }) => (
  <FlatList
    {...events("shelf" + index, true)}
    horizontal
    data={rows(30)}
    style={{ height: 100 }}
    keyExtractor={(card: number) => "c" + card}
    renderItem={({ item }: { item: number }) => (
      <Text style={{ width: 90, height: 90, margin: 5, backgroundColor: "#cccccc" }}>
        {"card " + index + "." + item}
      </Text>
    )}
  />
);
const Commanded = () => {
  const list = useRef<any>(null);
  return (
    <View>
      <Pressable
        style={{ height: 40, backgroundColor: "#ffcc00" }}
        onPress={() => list.current.scrollToOffset({ offset: 2100 })}
      />
      <Pressable
        style={{ height: 40, backgroundColor: "#ff9900" }}
        onPress={() => list.current.scrollToOffset({ offset: 700, animated: false })}
      />
      <FlatList
        {...events("list")}
        ref={list}
        data={rows(200)}
        style={{ height: 340 }}
        keyExtractor={(row: number) => "k" + row}
        renderItem={({ item }: { item: number }) => <Row index={item} />}
      />
    </View>
  );
};
const Slider = ({ holds }: { holds: boolean }) => {
  const pan = useRef<any>(null);
  pan.current ??= PanResponder.create({
    onStartShouldSetPanResponder: () => true,
    onPanResponderTerminationRequest: () => !holds,
    onPanResponderGrant: () => (note("grant"), holds),
    onPanResponderRelease: () => note("lifted"),
    onPanResponderTerminate: () => note("taken")
  });
  return (
    <View
      {...pan.current.panHandlers}
      style={{ height: 350, backgroundColor: "#ffcc00" }}
    />
  );
};
const box = { height: 420 };
const pages: Record<string, () => any> = {
  shelves: () => (
    <FlatList
      {...events("list")}
      style={box}
      data={rows(20)}
      keyExtractor={(row: number) => "s" + row}
      renderItem={({ item }: { item: number }) => <Shelf index={item} />}
    />
  ),
  nested: () => (
    <ScrollView {...events("outer")} style={box}>
      <ScrollView {...events("inner")} nestedScrollEnabled style={{ height: 250 }}>
        {rows(10).map((i) => (
          <Row key={i} index={i} />
        ))}
      </ScrollView>
      <View style={{ height: 1000, backgroundColor: "#eeeeee" }} />
    </ScrollView>
  ),
  unnested: () => (
    <ScrollView {...events("outer")} style={box}>
      <ScrollView {...events("inner")} style={{ height: 250 }}>
        {rows(10).map((i) => (
          <Row key={i} index={i} />
        ))}
      </ScrollView>
      <View style={{ height: 1000, backgroundColor: "#eeeeee" }} />
    </ScrollView>
  ),
  centered: () => (
    <FlatList
      {...events("list")}
      style={box}
      data={rows(60)}
      snapToInterval={100}
      snapToAlignment="center"
      keyExtractor={(row: number) => "k" + row}
      renderItem={({ item }: { item: number }) => <Row index={item} height={100} />}
    />
  ),
  freestart: () => (
    <ScrollView
      {...events("list")}
      style={box}
      snapToOffsets={[600, 1200]}
      snapToStart={false}
      overScrollMode="never"
    >
      {rows(40).map((i) => (
        <Row key={i} index={i} />
      ))}
    </ScrollView>
  ),
  sections: () => (
    <SectionList
      {...events("list")}
      style={box}
      stickySectionHeadersEnabled
      sections={rows(20).map((s) => ({ title: "part " + s, data: rows(10) }))}
      keyExtractor={(_: any, index: number) => "i" + index}
      renderSectionHeader={({ section }: any) => (
        <Text style={{ height: 30, backgroundColor: "#ffffff" }}>{section.title}</Text>
      )}
      renderItem={({ item }: any) => <Row index={item} height={50} />}
    />
  ),
  commanded: () => <Commanded />,
  yields: () => (
    <ScrollView {...events("list")} style={box}>
      <Slider holds={false} />
      <View style={{ height: 1000 }} />
    </ScrollView>
  ),
  holds: () => (
    <ScrollView {...events("list")} style={box}>
      <Slider holds />
      <View style={{ height: 1000 }} />
    </ScrollView>
  )
};

const App = () => {
  const names = Object.keys(pages);
  const [page, setPage] = useState(names[0]);
  const [text, setText] = useState("");
  show = setText;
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

AppRegistry.registerComponent("scrolling", () => App);
AppRegistry.runApplication("scrolling", { rootTag: 1 });

export default () => <window title="Scrolling">{renderApplication(1)}</window>;
