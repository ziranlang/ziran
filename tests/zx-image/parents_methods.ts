// Lists and texts whose parents are made of the methods that this program uses.
import { print } from "ziran";
import { look } from "./parents_methods.c";

const list = [3, 1, 2];
const text = "abc";
print(list.join("-"));
print(text.slice(1));
look(list, text);
