// tests/ui/react_glide_on.py watches this list while the program is
// busy: the window goes on with a scroll that has started.
import { useEffect, useRef } from "../../modules/react/index.c";
import {
  AppRegistry,
  ScrollView,
  StyleSheet,
  View
} from "../../modules/react/native.c";

const ROWS = Array.from({ length: 60 }, (_, index) => index);
const COLORS = ["#ff0000", "#00ff00", "#0000ff"];

function Page() {
  const list = useRef<any>(null);
  const blocked = useRef(false);
  const start = () => {
    blocked.current = false;
    list.current?.scrollTo({ y: 950, animated: true });
  };
  const scrolled = (event: any) => {
    const y = event.nativeEvent.contentOffset.y;
    if (blocked.current || y <= 0 || y >= 950) {
      return;
    }
    blocked.current = true;
    console.log("busy at " + y);
    setTimeout(() => {
      const end = Date.now() + 1500;
      while (Date.now() < end) {}
      console.log("free");
    }, 0);
  };
  useEffect(() => {
    console.log("ready");
    const timer = setTimeout(start, 1000);
    return () => clearTimeout(timer);
  }, []);
  return (
    <View style={styles.page}>
      <ScrollView
        ref={list}
        style={styles.list}
        onScroll={scrolled}
        scrollEventThrottle={16}
      >
        {ROWS.map((row) => (
          <View key={row} style={[styles.row, { backgroundColor: COLORS[row % 3] }]}>
            <View style={styles.label} />
          </View>
        ))}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  page: { flex: 1, backgroundColor: "#ffffff" },
  list: { marginTop: 20, height: 200, flexGrow: 0, borderRadius: 16 },
  row: { height: 50, overflow: "hidden" },
  label: {
    position: "absolute",
    left: 100,
    top: -10,
    width: 40,
    height: 80,
    backgroundColor: "#000000"
  }
});

AppRegistry.registerComponent("GlideOn", () => Page);
