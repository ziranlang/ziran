// Values whose parents have a key besides the methods that this program uses.
import { print } from "ziran";
import { look } from "./parents_added.c";

const list = [3, 1, 2];
const text = "abc";
print(list.join("-"), text.slice(1));
look(list, text);
print(list.join("+"), text.slice(2));
