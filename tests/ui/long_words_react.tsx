import { AppRegistry, Text, View, renderApplication } from "ziran/react/native";

const report = (name: string) => (event: any) => {
  const { width, height } = event.nativeEvent.layout;
  console.log(`box ${name} 0 0 ${width} ${height}`);
};

function Screen() {
  return (
    <View style={{ alignItems: "flex-start" }}>
      <Text onLayout={report("word")}>Unbreakable</Text>
      <View style={{ width: 60 }}>
        <Text onLayout={report("split")}>Unbreakable</Text>
      </View>
      <View style={{ flexDirection: "row", width: 100 }}>
        <Text style={{ flex: 1 }} onLayout={report("half")}>
          Unbreakable
        </Text>
        <Text style={{ flex: 1 }}>b</Text>
      </View>
    </View>
  );
}

AppRegistry.registerComponent("LongWords", () => Screen);
AppRegistry.runApplication("LongWords", { rootTag: 1 });
export default () => (
  <window title="Long words" w={400} h={200}>
    {renderApplication(1)}
  </window>
);
