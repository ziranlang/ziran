// The parts of React Native that apps use most, for react_native.py on every desktop system.
import React, { useEffect, useState } from "ziran/react";
import {
  AppRegistry,
  Appearance,
  Dimensions,
  FlatList,
  I18nManager,
  Modal,
  PixelRatio,
  Platform,
  Pressable,
  ScrollView,
  StyleSheet,
  Text,
  TextInput,
  View,
  renderApplication
} from "ziran/react/native";
import NetInfo, { type NetInfoState } from "ziran/react/netinfo";

const rows = Array.from({ length: 200 }, (_, index) => ({ id: `Row ${index}` }));

function report(name: string, value: unknown) {
  // Unlike console.log, this reaches a file at once.
  console.error(`${name} ${JSON.stringify(value)}`);
}

function Screen() {
  const [taps, setTaps] = useState(0);
  const [text, setText] = useState("");
  const [open, setOpen] = useState(false);
  useEffect(() => {
    report("system", {
      os: Platform.OS,
      version: Platform.Version,
      chosen: Platform.select({ windows: "windows", linux: "linux", default: "other" }),
      ratio: PixelRatio.get(),
      hairline: StyleSheet.hairlineWidth,
      screen: Dimensions.get("screen"),
      window: Dimensions.get("window"),
      scheme: Appearance.getColorScheme(),
      rtl: I18nManager.isRTL,
      language: I18nManager.getConstants().localeIdentifier
    });
    NetInfo.fetch().then((state: NetInfoState) => report("network", state.isConnected));
  }, []);
  return (
    <View style={styles.page}>
      <View style={styles.row}>
        <Pressable
          style={styles.button}
          onPress={() => {
            setTaps(taps + 1);
            report("taps", taps + 1);
          }}
        >
          <Text style={styles.label}>{`Taps ${taps}`}</Text>
        </Pressable>
        <Pressable style={styles.button} onPress={() => setOpen(true)}>
          <Text style={styles.label}>Open</Text>
        </Pressable>
      </View>
      <TextInput
        style={styles.field}
        value={text}
        placeholder="Type here"
        onChangeText={(value) => {
          setText(value);
          report("text", value);
        }}
      />
      <View style={styles.lists}>
        <ScrollView
          style={styles.list}
          onScroll={(event) => report("scroll", event.nativeEvent.contentOffset.y)}
        >
          {rows.slice(0, 40).map((row) => (
            <Text key={row.id} style={styles.item}>
              {row.id}
            </Text>
          ))}
        </ScrollView>
        <FlatList
          style={styles.list}
          data={rows}
          keyExtractor={(row) => row.id}
          onScroll={(event) => report("list", event.nativeEvent.contentOffset.y)}
          renderItem={({ item }) => <Text style={styles.item}>{item.id}</Text>}
        />
      </View>
      <Modal
        visible={open}
        transparent
        onShow={() => report("modal", "open")}
        onRequestClose={() => setOpen(false)}
      >
        <View style={styles.shade}>
          <View style={styles.dialog}>
            <Text>Über uns 你好 😀</Text>
            <Pressable
              style={styles.button}
              onPress={() => {
                setOpen(false);
                report("modal", "closed");
              }}
            >
              <Text style={styles.label}>Close</Text>
            </Pressable>
          </View>
        </View>
      </Modal>
    </View>
  );
}

const styles = StyleSheet.create({
  page: { width: 400, height: 500, padding: 20, backgroundColor: "#ffffff" },
  row: { flexDirection: "row", gap: 20, height: 40 },
  button: {
    width: 120,
    height: 40,
    borderRadius: 8,
    alignItems: "center",
    justifyContent: "center",
    backgroundColor: "#2d6cdf"
  },
  label: { color: "#ffffff", fontWeight: "600" },
  field: {
    height: 40,
    marginTop: 20,
    paddingHorizontal: 10,
    borderWidth: StyleSheet.hairlineWidth,
    borderColor: "#808080"
  },
  lists: { flexDirection: "row", gap: 20, marginTop: 20, height: 340 },
  list: { flex: 1, backgroundColor: "#f0f0f0" },
  item: { height: 30, paddingHorizontal: 10, lineHeight: 30 },
  shade: {
    flex: 1,
    alignItems: "center",
    justifyContent: "center",
    backgroundColor: "#00000080"
  },
  dialog: {
    width: 240,
    height: 160,
    padding: 20,
    justifyContent: "space-between",
    backgroundColor: "#ffffff"
  }
});

AppRegistry.registerComponent("ReactNative", () => Screen);
AppRegistry.runApplication("ReactNative", { rootTag: 1 });

export default () => (
  <window title="React Native" w={400} h={500}>
    {renderApplication(1)}
  </window>
);
