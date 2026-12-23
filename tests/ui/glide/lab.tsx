// Scroll views that write down how they move. Standard React Native only: the same file
// runs in a stock app and in Ziran, and record_device.py compares what they print.
import { useRef, useState } from "react";
import {
  type NativeScrollEvent,
  type NativeSyntheticEvent,
  ScrollView,
  type ScrollViewProps,
  Text,
  TouchableOpacity,
  View
} from "react-native";

const cases: { [name: string]: ScrollViewProps } = {
  plain: {},
  fast: { decelerationRate: "fast" },
  pages: { pagingEnabled: true },
  snaps: { snapToInterval: 130 },
  center: { snapToInterval: 130, snapToAlignment: "center" },
  one: { snapToInterval: 130, disableIntervalMomentum: true },
  across: { horizontal: true },
  short: {},
  nested: {}
};

const Item = ({ size, across }: { size: number; across: boolean }) => (
  <View
    style={{
      width: across ? size : undefined,
      height: across ? undefined : size,
      borderBottomWidth: 1,
      borderRightWidth: 1,
      borderColor: "#888888",
      backgroundColor: "#eeeeee"
    }}
  />
);

export default function Lab() {
  const [name, choose] = useState("plain");
  const [presses, press] = useState(0);
  const log = useRef<(string | number)[]>([]);
  const timer = useRef<ReturnType<typeof setTimeout> | undefined>(undefined);
  const across = name === "across";
  const count = name === "short" ? 8 : 400;

  // Everything is printed at once when nothing has moved for a second.
  const note = (what: string, event: NativeSyntheticEvent<NativeScrollEvent>) => {
    const { contentOffset } = event.nativeEvent;
    const place = across ? contentOffset.x : contentOffset.y;
    log.current.push(what, Date.now(), Math.round(place * 100) / 100);
    clearTimeout(timer.current);
    timer.current = setTimeout(() => {
      const entries = log.current;
      log.current = [];
      for (let at = 0; at < entries.length; at += 300) {
        console.log("LAB " + name + " " + entries.slice(at, at + 300).join(" "));
      }
      console.log("LAB end");
    }, 1000);
  };

  return (
    <View style={{ flex: 1, backgroundColor: "#ffffff" }}>
      <View style={{ height: 80, flexDirection: "row", flexWrap: "wrap" }}>
        {Object.keys(cases).map((title) => (
          <TouchableOpacity
            key={title}
            style={{ width: "20%", height: 40, backgroundColor: "#ccccff" }}
            onPress={() => {
              console.log("LAB press " + title);
              press((n) => n + 1);
              choose(title);
            }}
          >
            <Text>{title === name ? "[" + title + "] " + presses : title}</Text>
          </TouchableOpacity>
        ))}
      </View>
      <ScrollView
        key={name}
        style={{ height: 390, flexGrow: 0 }}
        scrollEventThrottle={1}
        onScroll={(event) => note("s", event)}
        onScrollBeginDrag={(event) => note("drag", event)}
        onScrollEndDrag={(event) => note("release", event)}
        onMomentumScrollBegin={(event) => note("glide", event)}
        onMomentumScrollEnd={(event) => note("rest", event)}
        {...cases[name]}
      >
        {name === "nested" && (
          <ScrollView style={{ height: 300 }}>
            <Item size={3000} across={false} />
          </ScrollView>
        )}
        {Array.from({ length: count }, (_, index) => (
          <Item key={index} size={60} across={across} />
        ))}
      </ScrollView>
    </View>
  );
}
