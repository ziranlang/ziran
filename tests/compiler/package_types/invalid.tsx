import {
  AsyncLocalStorage,
  Ctor,
  Image,
  ObjectMap,
  Platform,
  Registry,
  Texture,
  View,
  both,
  corner,
  createContext,
  first,
  flat,
  forwardRef,
  frozen,
  id,
  lexer,
  lists,
  memo,
  names,
  onData,
  pair,
  plain,
  table,
  tree,
  useContext,
  useReducer,
  validLinks,
  type FlatListProps,
  type Hidden,
  type StyleProp,
  type TokensList,
  type ViewStyle
} from "./declared.c";
interface Camera {
  snap(): string;
}
const theme = createContext<{ dark: boolean }>({ dark: true });
const reduced = useReducer((state: number, by: number) => state + by, 0);
const Sized = forwardRef<string, { size: number }>((props, ref) => props.size);
const Named = memo((props: { name: string }) => props.name);
const store = new AsyncLocalStorage<{ id: number }>();
declare const raw: unknown;
// Every statement below is wrong.
export const a: string = new ObjectMap<string, number>().get("a");
export const b: FlatListProps<string> = { data: [1], renderItem: (info) => info.index };
export const c: string = id(4);
first([1], 2);
both({ a: "x" });
export const d: string = new Ctor("x").value;
onData((x: number) => x);
export const e: string = table["x"];
names.add(3);
export const f: number = pair()[0];
export const g: string = tree.children[0].value;
export const h: StyleProp<ViewStyle> = [{ flex: "no" }];
export const i = Image.other;
export const j: Hidden = { a: 5 };
<View style={5} />;
export const k: TokensList = [];
export const l: number = lexer("x").links["a"].href;
store.run({ id: 1 }, (x: number) => x, "x");
store.run({ id: "x" }, () => 1);
new Texture(5);
flat<{ id: number }>({ data: [{ id: "x" }], renderItem: (info) => info.index });
export const m: number = Registry.getEnforcing<Camera>("camera").snap();
export const n: string | undefined = Platform.select<number>({ ios: 1 });
Platform.select<number>({ ios: "x" });
export const o: string = useContext(theme).dark;
reduced[1]("x");
Sized({ size: "x" });
Named({ name: 1 });
export const p: string = validLinks(raw) ? raw.count : "";
export const q: number = raw.count;
plain("x");
frozen.id = 2;
export const r: string[] = frozen.list;
corner[0] = 1;
export const u: [number, number] = corner;
lists[0].push(1);
