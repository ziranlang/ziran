// tests/android/font-size.py: prints the size of a text whenever the program starts.
import { AppRegistry, PixelRatio, Text, View } from "../../modules/react/native.c";

function App() {
  return (
    <View style={{ flexDirection: "row" }}>
      <Text
        style={{ fontSize: 20 }}
        onLayout={(event: any) =>
          console.log(
            "text " +
              PixelRatio.getFontScale().toFixed(2) +
              " " +
              Math.round(event.nativeEvent.layout.width)
          )
        }
      >
        The size of this text
      </Text>
    </View>
  );
}

AppRegistry.registerComponent("FontSize", () => App);
