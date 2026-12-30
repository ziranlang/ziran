import React from "../../../../modules/react/index.c";
import {
  AppRegistry,
  Platform,
  StatusBar,
  Text,
  View
} from "../../../../modules/react/native.c";

/* What only a phone can answer. own.py reads it there and asks Android the same. */
const answers = [Platform.OS, Platform.Version, StatusBar.currentHeight];

function Screen() {
  return (
    <View>
      <Text>{`answers ${JSON.stringify(answers)}`}</Text>
    </View>
  );
}

AppRegistry.registerComponent("own", () => Screen);
console.log("answers", JSON.stringify(answers));
