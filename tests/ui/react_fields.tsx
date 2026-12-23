import {
  AppRegistry,
  renderApplication,
  TextInput,
  View
} from "../../modules/react/native.c";

/* Fields in a column, from top to bottom 40 high with 10 between them. */
const line = { height: 40, borderWidth: 2, borderColor: "#ff000080" };
const App = () => (
  <View style={{ flex: 1, backgroundColor: "#ffffff", padding: 20, gap: 10 }}>
    <TextInput style={line} />
    <TextInput style={[line, { width: 100 }]} />
    <TextInput style={[line, { alignSelf: "center", width: 100 }]} />
    <TextInput style={[line, { maxWidth: 200, backgroundColor: "#0000ff" }]} />
    <TextInput multiline style={line} />
    <View style={line} />
    <TextInput style={{ height: 40 }} />
  </View>
);

AppRegistry.registerComponent("Fields", () => App);
AppRegistry.runApplication("Fields", { rootTag: 1 });
export default () => (
  <window title="Fields" w={400} h={400}>
    {renderApplication(1)}
  </window>
);
