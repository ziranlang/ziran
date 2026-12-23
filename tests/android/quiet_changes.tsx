// tests/ui/react_quiet_changes.py: changes that no component's state knows of still appear.
import { useEffect, useRef, useState } from "../../modules/react/index.c";
import {
  Animated,
  AppRegistry,
  Image,
  ScrollView,
  TextInput,
  View
} from "../../modules/react/native.c";

const strip = { height: 40, backgroundColor: "#0000ff" };
let drawn = 0;

function Late() {
  const [red, setRed] = useState(false);
  useEffect(() => {
    setTimeout(() => {
      Promise.resolve().then(() => {
        setRed(true);
        console.log("promise");
      });
    }, 8500);
  }, []);
  return <View style={[strip, red && { backgroundColor: "#ff0000" }]} />;
}

function App() {
  drawn++;
  const box = useRef<any>(null),
    scroll = useRef<any>(null),
    field = useRef<any>(null);
  const plain = useRef(new Animated.Value(0)).current,
    driven = useRef(new Animated.Value(0)).current;
  useEffect(() => {
    const step = (at: number, name: string, work: () => void) =>
      setTimeout(() => {
        work();
        console.log(name);
      }, at);
    step(1000, "native-props", () => {
      box.current.setNativeProps({ style: { backgroundColor: "#ff0000" } });
    });
    step(2500, "value", () => {
      plain.setValue(1);
    });
    step(4000, "driver", () => {
      Animated.timing(driven, {
        toValue: 1,
        duration: 100,
        useNativeDriver: true
      }).start();
    });
    step(5500, "scroll", () => {
      scroll.current.scrollTo({ y: 40, animated: false });
    });
    step(7000, "field", () => {
      field.current.focus();
    });
    step(10000, "drawn " + drawn, () => {});
  }, []);
  return (
    <View style={{ flex: 1, backgroundColor: "#0000ff" }}>
      <View ref={box} style={strip} />
      <Animated.View
        style={[
          strip,
          {
            backgroundColor: plain.interpolate({
              inputRange: [0, 1],
              outputRange: ["#0000ff", "#ff0000"]
            })
          }
        ]}
      />
      <Animated.View style={[strip, { backgroundColor: "#ff0000", opacity: driven }]} />
      <ScrollView ref={scroll} style={{ height: 40, flexGrow: 0 }}>
        <View style={strip} />
        <View style={[strip, { backgroundColor: "#ff0000" }]} />
      </ScrollView>
      <Late />
      <Image
        source={{ uri: "http://127.0.0.1:1/late.png" }}
        onLoad={() => console.log("loaded")}
        onError={(event: any) => console.log("failed " + event.nativeEvent.error)}
        style={{ width: 400, height: 40 }}
      />
      <TextInput
        ref={field}
        onFocus={() => console.log("focused")}
        style={{ height: 40 }}
      />
    </View>
  );
}
AppRegistry.registerComponent("Quiet", () => App);
