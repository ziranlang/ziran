import { service } from "ziran";
import { useState } from "ziran/react";
import {
  AppRegistry,
  Image,
  Pressable,
  Text,
  View,
  renderApplication
} from "ziran/react/native";

/* tests/ui/react_service_pictures.py writes the photos. */
const folder = service("image-folders");
const send = (request: Record<string, unknown>) =>
  JSON.parse(folder(JSON.stringify(request)) ?? "{}") as {
    state: string;
    image: number;
  };

send({ op: "restore", location: "PICTURES" });
const photos = [0, 1].map((index) => send({ op: "image", index }).image);
const style = { width: 200, height: 100, marginTop: 10, backgroundColor: "#0000ff" };

const App = () => {
  const [shown, show] = useState(false);
  const read = () =>
    photos.every((image) => send({ op: "poll", image }).state !== "pending");
  return (
    <View>
      <Pressable
        style={{ height: 40, backgroundColor: "#cccccc" }}
        onPress={() => !shown && read() && show(true)}
      >
        <Text>show</Text>
      </Pressable>
      {shown && <Image source={{ __ziranImage: photos[0] } as any} style={style} />}
      {shown && (
        <Image
          source={{ __ziranImage: photos[1] } as any}
          style={style}
          onLoad={() => console.log("loaded")}
        />
      )}
    </View>
  );
};

AppRegistry.registerComponent("pictures", () => App);
AppRegistry.runApplication("pictures", { rootTag: 1 });

export default () => (
  <window title="Service pictures" w={400} h={300}>
    {renderApplication(1)}
  </window>
);
