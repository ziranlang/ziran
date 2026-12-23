// tests/android/safe-area.py: no bar covers a Ziran app, whenever it asks.
import { useEffect, useRef } from "../../modules/react/index.c";
import { AppRegistry, View } from "../../modules/react/native.c";
import {
  initialWindowMetrics,
  SafeAreaProvider,
  useSafeAreaInsets
} from "../../modules/react/safe-area.c";

const top = initialWindowMetrics?.insets.top ?? 0;
console.log("before " + top);

function Page() {
  const insets = useSafeAreaInsets(),
    header = useRef<any>(null);
  console.log("draw " + insets.top + " " + insets.bottom);
  useEffect(() => {
    setTimeout(() => {
      header.current.measureInWindow((_x: number, y: number) => {
        console.log("header " + y);
        console.log("ready");
      });
    }, 1500);
  }, []);
  return (
    <View style={{ flex: 1, paddingTop: insets.top }}>
      <View ref={header} style={{ height: 50, backgroundColor: "#0000ff" }} />
    </View>
  );
}

AppRegistry.registerComponent("SafeArea", () => () => (
  <SafeAreaProvider>{() => <Page />}</SafeAreaProvider>
));
