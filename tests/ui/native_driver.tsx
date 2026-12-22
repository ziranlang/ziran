import { createRoot, useEffect, useRef, useState } from "ziran/react";
import { Animated, Easing, Pressable, Text, View } from "ziran/react/native";

// Keep the program busy, as a large redraw would.
function block(milliseconds: number): void {
  const end = performance.now() + milliseconds;
  while (performance.now() < end) {}
}

function report(name: string, event: any): void {
  console.log(name, event.nativeEvent.locationX, event.nativeEvent.locationY);
}

function Row({ top, children }: { top: number; children: any }) {
  return (
    <View style={{ position: "absolute", left: 0, top, width: 340, height: 20 }}>
      {children}
    </View>
  );
}

const box = { width: 20, height: 20, backgroundColor: "#ff0000" };

function Screen() {
  const linear = useRef(new Animated.Value(0)).current;
  const eased = useRef(new Animated.Value(0)).current;
  const spring = useRef(new Animated.Value(0)).current;
  const fade = useRef(new Animated.Value(1)).current;
  const program = useRef(new Animated.Value(0)).current;
  const stopped = useRef(new Animated.Value(0)).current;
  const pressed = useRef(new Animated.Value(0)).current;
  const looped = useRef(new Animated.Value(0)).current;
  const placed = useRef(new Animated.Value(0)).current;
  const [count, setCount] = useState(0);
  useEffect(() => {
    const run = (
      value: Animated.Value,
      toValue: number,
      native: boolean,
      easing: any
    ) =>
      Animated.timing(value, {
        toValue,
        duration: 3000,
        easing,
        useNativeDriver: native
      }).start();
    run(linear, 300, true, Easing.linear);
    run(eased, 300, true, Easing.inOut(Easing.ease));
    run(fade, 0, true, Easing.linear);
    run(program, 300, false, Easing.linear);
    run(stopped, 300, true, Easing.linear);
    run(pressed, 300, true, Easing.linear);
    Animated.spring(spring, {
      toValue: 200,
      stiffness: 6,
      damping: 2,
      mass: 1,
      useNativeDriver: true
    }).start();
    Animated.loop(
      Animated.timing(looped, {
        toValue: 60,
        duration: 600,
        easing: Easing.linear,
        useNativeDriver: true
      })
    ).start();
    run(placed, 300, true, Easing.linear);
    // The pauses never touch: views move on for 250 ms without the program.
    const timer = setInterval(() => {
      setCount((n) => n + 1);
      block(200);
    }, 500);
    setTimeout(() => {
      stopped.stopAnimation((value) => console.log(`stopped ${value}`));
      block(150);
    }, 1250);
    setTimeout(() => {
      placed.setValue(250);
      block(150);
    }, 1750);
    setTimeout(() => clearInterval(timer), 3500);
  }, []);
  const at = (value: Animated.Value) => [box, { transform: [{ translateX: value }] }];
  return (
    <View style={{ width: 340, height: 280, backgroundColor: "#000000" }}>
      <Row top={0}>
        <Animated.View style={at(linear)} />
      </Row>
      <Row top={30}>
        <Animated.View style={at(eased)} />
      </Row>
      <Row top={60}>
        <Animated.View style={at(spring)} />
      </Row>
      <Row top={90}>
        <Animated.View style={[box, { opacity: fade }]} />
      </Row>
      <Row top={120}>
        <Animated.View style={at(program)} />
      </Row>
      <Row top={150}>
        <Animated.View style={at(stopped)} />
      </Row>
      <Row top={180}>
        <Animated.View style={at(pressed)}>
          <Pressable
            style={{ width: 20, height: 20 }}
            onPressIn={(event: any) => report("touched", event)}
            onPress={(event: any) => report("pressed", event)}
          />
        </Animated.View>
      </Row>
      <Row top={210}>
        <Animated.View style={at(looped)} />
      </Row>
      <Row top={240}>
        <Animated.View style={at(placed)} />
      </Row>
      <Text style={{ position: "absolute", top: 262, color: "#0000ff", fontSize: 10 }}>
        {count}
      </Text>
    </View>
  );
}

const render = createRoot(Screen);

export default (
  <window title="Native driver" w={340} h={280} bg="#000000">
    {render()}
  </window>
);
