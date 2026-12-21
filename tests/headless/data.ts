import { print, readData, writeData } from "ziran";

const namespace = "headless-provider-proof";
const previous: number = readData(namespace, "count", 0);
writeData(namespace, "count", previous + 1);
writeData(namespace, "label", "saved");
if (readData<string>(namespace, "label", "absent") !== "saved") {
  throw new Error("headless data provider did not preserve the string");
}
print(previous + 1);
