// Pressables with android_ripple. tests/android/ripple.py holds a finger on each of them
// and looks at the color around it.
import { AppRegistry, Pressable, View } from "../../modules/react/native.c";

const CASES: any[] = [
  { color: "#ff0000" },
  { color: "#ff0000", alpha: 0.25 },
  { color: "#ff0000", borderless: true, radius: 30 },
  { foreground: true, color: "#00ff00" },
  { borderless: false },
  { alpha: 0.5 }
];

function App() {
  return (
    <View style={{ flex: 1, backgroundColor: "#ffffff" }}>
      {CASES.map((ripple, index) => (
        <Pressable
          key={index}
          android_ripple={ripple}
          onPressIn={() => console.log("in " + index)}
          onPressOut={() => console.log("out " + index)}
          style={{ height: 80, margin: 10 }}
        />
      ))}
    </View>
  );
}

AppRegistry.registerComponent("Ripple", () => App);
setTimeout(() => console.log("ready"), 1500);
