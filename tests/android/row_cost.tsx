// What drawing the rows of a list again costs: 30 rows of three tiles, in milliseconds a
// row until React has the new tree. Each kind adds something to the one before.
import { useLayoutEffect, useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  FlatList,
  Pressable,
  StyleSheet,
  Text,
  View
} from "../../modules/react/native.c";

const ROWS = Array.from({ length: 30 }, (_, i) => i);
const KINDS = ["empty", "views", "pressables", "tiles"];
const ROUNDS = 15;
const times: number[][] = KINDS.map(() => []);
let start = 0;

function Tile({ kind, name }: { kind: number; name: string }) {
  if (kind === 1) {
    return <View style={styles.tile} />;
  }
  if (kind === 2) {
    return <Pressable style={styles.tile} onPress={() => {}} />;
  }
  return (
    <Pressable
      accessibilityLabel={"Photo " + name}
      onPress={() => {}}
      onLongPress={() => {}}
      style={({ pressed }) => [styles.tile, pressed && styles.pressed]}
    >
      <View style={styles.frame}>
        <Text style={styles.name}>{name}</Text>
      </View>
    </Pressable>
  );
}

function App() {
  const [step, setStep] = useState<number>(0);
  const kind = Math.floor(step / ROUNDS);
  useLayoutEffect(() => {
    if (start && step % ROUNDS) {
      times[kind].push(performance.now() - start);
    }
    if (step === KINDS.length * ROUNDS - 1) {
      KINDS.forEach((name, i) => {
        const list = times[i].slice().sort((a, b) => a - b);
        const middle = list[Math.floor(list.length / 2)] / ROWS.length;
        console.log("cost " + name + " " + middle.toFixed(3));
      });
      console.log("ready");
      return;
    }
    setTimeout(() => {
      start = performance.now();
      setStep(step + 1);
    }, 150);
  }, [step]);
  return (
    <FlatList
      data={ROWS}
      extraData={step}
      initialNumToRender={30}
      keyExtractor={(item: number) => "k" + item}
      getItemLayout={(_: any, index: number) => ({
        length: 60,
        offset: 60 * index,
        index
      })}
      renderItem={({ item }: { item: number }) => (
        <View style={styles.row}>
          {kind > 0 &&
            [0, 1, 2].map((i) => <Tile key={i} kind={kind} name={item + "." + i} />)}
        </View>
      )}
    />
  );
}

const styles = StyleSheet.create({
  row: { height: 60, flexDirection: "row" },
  tile: { width: 100, height: 58, margin: 1 },
  pressed: { opacity: 0.5 },
  frame: { flex: 1, backgroundColor: "#335577", overflow: "hidden" },
  name: { color: "#ffffff", fontSize: 12 }
});

AppRegistry.registerComponent("Cost", () => App);
