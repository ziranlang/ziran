import { useRef, useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  PanResponder,
  Pressable,
  Text,
  View
} from "../../modules/react/native.c";

/* Who answers to a contact, as React Native decides it. Every line is one call. */
const say = (...words: any[]) => console.log(words.join(" "));
const all = (name: string, wants: Record<string, any> = {}) =>
  Object.fromEntries(
    [
      "onStartShouldSetResponderCapture",
      "onStartShouldSetResponder",
      "onMoveShouldSetResponderCapture",
      "onMoveShouldSetResponder",
      "onResponderGrant",
      "onResponderStart",
      "onResponderMove",
      "onResponderEnd",
      "onResponderRelease",
      "onResponderTerminationRequest",
      "onResponderTerminate",
      "onResponderReject"
    ].map((key) => [
      key,
      (event: any) => {
        say(name, key.slice(2));
        const want = wants[key];
        return typeof want === "function" ? want(event) : want;
      }
    ])
  );
const yes = () => true;
const row = { height: 30, backgroundColor: "#dddddd", marginBottom: 5 };

function App() {
  const [count, setCount] = useState(0);
  const pan = useRef(
    PanResponder.create({
      onMoveShouldSetPanResponderCapture: (_: any, { dx }: any) => Math.abs(dx) > 5,
      onPanResponderGrant: () => say("pan grant"),
      onPanResponderRelease: (_: any, { dx }: any) => say("pan release", dx > 20)
    })
  ).current;
  return (
    <View style={{ paddingTop: 40 }}>
      <View {...all("outer")}>
        <View {...all("inner", { onStartShouldSetResponder: yes })} style={row} />
      </View>
      <View {...all("taker", { onMoveShouldSetResponder: yes })}>
        <View
          {...all("giver", {
            onStartShouldSetResponder: yes,
            onResponderTerminationRequest: yes
          })}
          style={row}
        />
      </View>
      <View {...all("asker", { onMoveShouldSetResponder: yes })}>
        <View
          {...all("keeper", {
            onStartShouldSetResponder: yes,
            onResponderTerminationRequest: () => false
          })}
          style={row}
        />
      </View>
      <View {...pan.panHandlers}>
        <Pressable
          style={row}
          onPress={() => {
            say("row press", count);
            setCount(count + 1);
          }}
        />
      </View>
      <View {...pan.panHandlers}>
        <Pressable
          style={row}
          onPress={() => say("held press")}
          onPressIn={() => say("held in")}
          onPressOut={() => say("held out")}
        />
      </View>
      <View
        onStartShouldSetResponderCapture={yes}
        onResponderGrant={() => say("first")}
      >
        <Pressable style={row} onPress={() => say("never")} />
      </View>
      <Text>{count}</Text>
    </View>
  );
}

AppRegistry.registerComponent("Responder", () => App);
setTimeout(() => say("ready"), 1000);
