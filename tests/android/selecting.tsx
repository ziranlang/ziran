import { useState } from "../../modules/react/index.c";
import {
  AppRegistry,
  FlatList,
  ImageBackground,
  renderApplication,
  ScrollView,
  Text,
  TextInput,
  View
} from "../../modules/react/native.c";

/* Text that a long press selects, and text that it does not. selecting.py reads the log
 * at the top, and pastes what it copied into the field. */
const big = { fontSize: 20, lineHeight: 30 };
const App = () => {
  const [log, setLog] = useState("");
  const [field, setField] = useState("");
  const note = (text: string) => setLog((before) => before + " " + text);
  return (
    <View>
      <Text style={{ height: 30, fontSize: 12 }}>{"log:" + log}</Text>
      <TextInput
        accessibilityLabel="field"
        style={{ height: 50, backgroundColor: "#dddddd" }}
        value={field}
        onChangeText={setField}
      />
      <ScrollView style={{ height: 420 }} onScrollBeginDrag={() => note("drag")}>
        <Text style={big}>plain words stay</Text>
        <Text selectable style={big}>
          alpha beta gamma delta epsilon zeta eta theta iota kappa lambda mu
        </Text>
        <Text selectable style={big} onPress={() => note("press")}>
          press me here
        </Text>
        <Text
          selectable
          style={big}
          onPress={() => note("press2")}
          onLongPress={() => note("long2")}
        >
          hold me here
        </Text>
        <Text selectable style={big}>
          {"see "}
          <Text style={{ color: "#0000ff" }} onPress={() => note("link")}>
            this link
          </Text>
          {" and more"}
        </Text>
        <Text selectable numberOfLines={1} style={big}>
          one line that is far too long for the width of a small phone and ends early
        </Text>
        <Text selectable style={big}>
          {"👩🏽‍🚀 e\u0301tude 한국어 ไทยแลนด์"}
        </Text>
        <FlatList
          scrollEnabled={false}
          data={["first row here", "second row there"]}
          renderItem={({ item }) => (
            <Text selectable style={big}>
              {item}
            </Text>
          )}
        />
        <ImageBackground
          source={{ uri: "none" }}
          style={{ marginTop: 7, marginLeft: 9, width: 40, height: 20 }}
          onLayout={({ nativeEvent: { layout } }) =>
            note("at" + layout.x + "," + layout.y)
          }
        />
        <View style={{ height: 800, backgroundColor: "#eeeeee" }} />
      </ScrollView>
    </View>
  );
};

AppRegistry.registerComponent("selecting", () => App);
AppRegistry.runApplication("selecting", { rootTag: 1 });

export default () => <window title="Selecting">{renderApplication(1)}</window>;
