import { useRef, useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  FlatList,
  Image,
  Pressable,
  RefreshControl,
  renderApplication,
  ScrollView,
  Text,
  TextInput,
  TouchableNativeFeedback,
  TouchableWithoutFeedback,
  View
} from "../../modules/react/native.c";

/* Properties that apps set often, each with something to see or to read in the log at
 * the top. properties.py uses the pages. The same file runs in stock React Native. */
let log: string[] = [];
let show: (text: string) => void = () => {};
const note = (text: string) => {
  console.log(text);
  log.push(text);
  show(log.join(" "));
};
const size = (name: string) => (event: any) => {
  const { width, height } = event.nativeEvent.layout;
  note(name + Math.round(width) + "x" + Math.round(height));
};
const at = (touch: any) => Math.round(touch.pageX) + "," + Math.round(touch.pageY);
const touches = (name: string) => {
  const tell = (what: string) => (event: any) => {
    const { touches: down, changedTouches: changed } = event.nativeEvent;
    note(`${name}:${what}${down.length}/${changed.length}@${at(event.nativeEvent)}`);
  };
  let moved = false;
  return {
    onTouchStartCapture: tell("Start"),
    onTouchStart: tell("start"),
    onTouchMove: (event: any) => {
      if (!moved) tell("move")(event);
      moved = true;
    },
    onTouchEnd: (event: any) => {
      moved = false;
      tell("end")(event);
    },
    onTouchEndCapture: tell("End"),
    onTouchCancel: (event: any) => {
      moved = false;
      tell("cancel")(event);
    }
  };
};
const focus = (name: string) => ({
  onFocus: () => note(name + "+"),
  onBlur: () => note(name + "-")
});
const line = { fontSize: 20, borderWidth: 1, borderColor: "#dddddd" };
const field = { width: 160, height: 60, backgroundColor: "#eeeeee", margin: 2 };
const words = "The quick brown fox jumps over the lazy dog and runs away";
const picture =
  "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAYAAAAECAIAAAAiZtkUAAAAHElEQVR4nGNgYDgBRP8ZGIAIwmbAIoTMgbIxhQAdMRVVgOd1QwAAAABJRU5ErkJggg==";

const Offsets = () => {
  const [offset, setOffset] = useState(130);
  const [count, setCount] = useState(20);
  let last = useRef(0);
  return (
    <View>
      <Pressable
        style={{ height: 40, backgroundColor: "#ffcc00" }}
        onPress={() => setOffset(offset + 200)}
      />
      <Pressable
        style={{ height: 40, backgroundColor: "#ff9900" }}
        onPress={() => setCount(count + 5)}
      />
      <ScrollView
        style={{ height: 200 }}
        contentOffset={{ x: 0, y: offset }}
        scrollEventThrottle={600}
        onContentSizeChange={(width, height) => note("size" + width + "x" + height)}
        onScroll={(event) => {
          last.current++;
          note(last.current + ":" + Math.round(event.nativeEvent.contentOffset.y));
        }}
      >
        {Array.from({ length: count }, (_, i) => (
          <Text key={i} style={{ height: 50 }}>
            {"row " + i}
          </Text>
        ))}
      </ScrollView>
    </View>
  );
};
const Kept = () => {
  const [first, setFirst] = useState(100);
  const rows = Array.from({ length: 130 - first }, (_, i) => first + i);
  return (
    <View>
      <Pressable
        style={{ height: 40, backgroundColor: "#ffcc00" }}
        onPress={() => setFirst(first - 3)}
      />
      <ScrollView
        style={{ height: 200 }}
        onScroll={(event) => note("rows" + event.nativeEvent.contentOffset.y)}
        maintainVisibleContentPosition={{
          minIndexForVisible: 1,
          autoscrollToTopThreshold: 20
        }}
      >
        {rows.map((row) => (
          <Text key={row} style={{ height: 50 }}>
            {"row " + row}
          </Text>
        ))}
      </ScrollView>
      <FlatList
        style={{ height: 150 }}
        data={rows}
        keyExtractor={(row: number) => "k" + row}
        onScroll={(event) => note("cards" + event.nativeEvent.contentOffset.y)}
        maintainVisibleContentPosition={{ minIndexForVisible: 0 }}
        renderItem={({ item }: { item: number }) => (
          <Text style={{ height: 50 }}>{"card " + item}</Text>
        )}
      />
    </View>
  );
};
const pages: Record<string, () => any> = {
  fonts: () => (
    <View style={{ alignItems: "flex-start" }}>
      <Text onLayout={size("plain")}>Some words</Text>
      <Text onLayout={size("sized")} style={line}>
        Some <Text style={{ fontSize: 30 }}>words</Text>
      </Text>
      <Text onLayout={size("fixed")} style={line} allowFontScaling={false}>
        Some <Text style={{ fontSize: 30 }}>words</Text>
      </Text>
      <Text onLayout={size("most")} style={line} maxFontSizeMultiplier={1.1}>
        Some <Text style={{ fontSize: 30 }}>words</Text>
      </Text>
      <Text
        onLayout={size("lines")}
        style={{ fontSize: 16, lineHeight: 30, letterSpacing: 3 }}
      >
        Some words
      </Text>
      <TextInput onLayout={size("field")} defaultValue="Some words" style={line} />
      <TextInput
        onLayout={size("fixedfield")}
        defaultValue="Some words"
        style={line}
        allowFontScaling={false}
      />
    </View>
  ),
  fields: () => (
    <View style={{ flexDirection: "row", flexWrap: "wrap" }}>
      <TextInput
        style={field}
        defaultValue="red line"
        underlineColorAndroid="#ff0000"
        selectTextOnFocus
      />
      <TextInput style={field} defaultValue="no line" />
      {(["auto", "top", "center", "bottom"] as const).map((align) => (
        <TextInput
          key={align}
          style={field}
          defaultValue={align}
          textAlignVertical={align}
        />
      ))}
      <TextInput style={field} multiline defaultValue="many" />
      {(["auto", "top", "center", "bottom"] as const).map((align) => (
        <TextInput
          key={"many" + align}
          style={field}
          multiline
          defaultValue={"many " + align}
          textAlignVertical={align}
        />
      ))}
    </View>
  ),
  lines: () => (
    <Text
      style={{ width: 200, fontSize: 18 }}
      onTextLayout={(event: any) =>
        note(
          event.nativeEvent.lines
            .map((it: any) =>
              [
                it.text,
                ...[it.x, it.y, it.width, it.height, it.ascender, it.descender].map(
                  (value) => Math.round(value * 10) / 10
                ),
                Math.round(it.capHeight * 10) / 10,
                Math.round(it.xHeight * 10) / 10
              ].join("|")
            )
            .join("/")
        )
      }
    >
      {words}
    </Text>
  ),
  touches: () => (
    <View {...touches("a")} style={{ height: 420 }}>
      <Pressable
        {...touches("b")}
        onPress={() => note("press")}
        style={{ height: 60, backgroundColor: "#ff8888" }}
      >
        <Text>button</Text>
      </Pressable>
      <Text {...touches("t")} style={{ height: 40 }}>
        words
      </Text>
      <ScrollView {...touches("s")} style={{ height: 200, backgroundColor: "#dddddd" }}>
        <View {...touches("c")} style={{ height: 900 }} />
      </ScrollView>
    </View>
  ),
  slop: () => (
    <View style={{ height: 420, paddingTop: 60, paddingLeft: 60 }}>
      <View style={{ width: 60, height: 60, backgroundColor: "#dddddd" }}>
        <Pressable
          hitSlop={{ top: 30, left: 10, bottom: 5 }}
          onPress={() => note("one")}
          style={{ width: 40, height: 40, backgroundColor: "#ff8888" }}
        />
      </View>
      <Pressable
        hitSlop={30}
        onPress={() => note("two")}
        style={{ width: 40, height: 40, marginTop: 40, backgroundColor: "#88ff88" }}
      />
      <Pressable
        onPress={() => note("three")}
        style={{ width: 40, height: 40, marginTop: 20, backgroundColor: "#8888ff" }}
      />
      <View style={{ overflow: "hidden", width: 60, marginTop: 40 }}>
        <Pressable
          hitSlop={30}
          onPress={() => note("four")}
          style={{ width: 40, height: 40, backgroundColor: "#ffcc00" }}
        />
      </View>
    </View>
  ),
  focus: () => (
    <View {...focus("a")}>
      <Pressable
        {...focus("b")}
        onPress={() => note("press")}
        style={{ height: 40, backgroundColor: "#ff8888" }}
      />
      <View
        {...focus("v")}
        focusable
        style={{ height: 40, backgroundColor: "#88ff88" }}
      />
      <TextInput {...focus("f")} defaultValue="words" style={{ height: 50 }} />
      <TextInput {...focus("g")} defaultValue="more" style={{ height: 50 }} />
    </View>
  ),
  offsets: () => <Offsets />,
  kept: () => <Kept />,
  images: () => (
    <View>
      <Image
        source={{ uri: picture }}
        style={{ width: 60, height: 40 }}
        onLoadStart={() => note("start")}
        onLoad={(event: any) => note("load" + JSON.stringify(event.nativeEvent.source))}
        onLoadEnd={() => note("end")}
        onError={() => note("error")}
      />
      <Image
        source={{ uri: "file:///nowhere.png" }}
        style={{ width: 60, height: 40 }}
        onLoadStart={() => note("start2")}
        onLoad={() => note("load2")}
        onLoadEnd={() => note("end2")}
        onError={() => note("error2")}
      />
      <Image
        source={{ uri: picture }}
        style={{ width: 60, height: 40 }}
        tintColor="#ff00ff"
      />
      <Image
        source={{ uri: picture }}
        style={{ width: 120, height: 80 }}
        blurRadius={6}
      />
    </View>
  ),
  ripples: () => (
    <View style={{ padding: 30 }}>
      {[
        { color: "#ff0000" },
        { color: "#ff0000", borderless: true },
        { color: "#ff0000", radius: 20 },
        { color: "#0000ff", foreground: true }
      ].map((ripple, i) => (
        <Pressable
          key={i}
          android_ripple={ripple}
          style={{
            height: 50,
            margin: 8,
            borderRadius: 12,
            backgroundColor: "#dddddd"
          }}
        >
          <View style={{ width: 100, height: 25, backgroundColor: "#88ff88" }} />
        </Pressable>
      ))}
      <TouchableNativeFeedback
        background={TouchableNativeFeedback.Ripple("#ff0000", false)}
        testID="native"
      >
        <View style={{ height: 50, margin: 8, backgroundColor: "#dddddd" }} />
      </TouchableNativeFeedback>
      <TouchableWithoutFeedback testID="without" onPress={() => note("without")}>
        <View style={{ height: 50, margin: 8, backgroundColor: "#cccccc" }} />
      </TouchableWithoutFeedback>
    </View>
  ),
  refresh: () => (
    <ScrollView
      style={{ height: 400 }}
      refreshControl={<RefreshControl refreshing progressViewOffset={100} />}
    >
      <Text style={{ height: 300, backgroundColor: "#dddddd" }}>words</Text>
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
      <Text allowFontScaling={false} style={{ height: 60, fontSize: 8 }}>
        {"log: " + text}
      </Text>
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

AppRegistry.registerComponent("properties", () => App);
AppRegistry.runApplication("properties", { rootTag: 1 });

export default () => (
  <window title="Properties" w={411} h={800}>
    {renderApplication(1)}
  </window>
);
