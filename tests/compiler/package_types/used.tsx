import {
  AsyncLocalStorage,
  Ctor,
  Image,
  ObjectMap,
  Platform,
  Registry,
  View,
  both,
  corner,
  createContext,
  first,
  flat,
  forwardRef,
  frozen,
  id,
  keyed,
  lexer,
  lists,
  marked,
  memo,
  names,
  onData,
  pair,
  plain,
  ro,
  table,
  timer,
  total,
  tree,
  useContext,
  useReducer,
  validLinks,
  type Counted,
  type FlatListProps,
  type Hidden,
  type Links,
  type Pair,
  type Span,
  type StyleProp,
  type Token,
  type ViewStyle
} from "./declared.c";

interface Camera {
  snap(): string;
}

const styles: StyleProp<ViewStyle> = [
  { flex: 1 },
  null,
  [{ flex: 2, "aria-label": "x" }]
];
<View style={{ a: 1, flex: 2 }} />;
<View style={styles} />;

const map = new ObjectMap<string, number>();
map.put("a", 1);
export const got: number | null = map.get("a");
export const same: number = id(4);
export const text: string = first(["a"], "b");
export const stat: number = Image.stat;
Image("x");
ro({ a: ["x"], b: [1] });
export const joined: string = both({ a: "x", b: 1 });
export const made: number = new Ctor("x").value;
export const extra: string = new Ctor("x").extra;
export const waited: Promise<void> = timer(3);
export const waitedText: Promise<string> = timer(3, "x");
onData((x) => x.length);
export const has: boolean = names.has("x");
export const entry: number = table["x"];
export const wide: number | bigint = keyed("x");
marked("x");
export const member = marked.anything;
flat<{ id: number }>({ data: [{ id: 1 }], renderItem: (info) => info.item.id });
export const list: FlatListProps<string> = {
  data: ["a"],
  renderItem: (info) => info.index
};
export const deep: number = tree.children[0].children[0].value;
export const two: Pair = pair();
export const span: Span = [1, 2];
export const hidden: Hidden = { a: 5n };
export const links: Links = { a: { href: "/" } };

const tokens = lexer("[a]: /x");
export const token: Token = tokens[0];
export const href: string = tokens.links["a"].href;
const store = new AsyncLocalStorage<{ id: number }>();
export const current: number | undefined = store.getStore()?.id;
export const ran: string = store.run({ id: 1 }, (a: number, b: string) => b, 1, "x");

const camera = Registry.get<Camera>("camera");
export const snap: string | null = camera === null ? null : camera.snap();
export const surely: string = Registry.getEnforcing<Camera>("camera").snap();
export const chosen: number | undefined = Platform.select({ ios: 1, default: 2 });
const theme = createContext<{ dark: boolean }>({ dark: true });
export const dark: boolean = useContext(theme).dark;
const [sum, add] = useReducer((state: number, by: number) => state + by, 0);
add(sum);
const lazy = useReducer(
  (state: number, by: number) => state + by,
  "7",
  (from: string) => 7
);
export const started: number = lazy[0];
const Sized = forwardRef<string, { size: number }>((props, ref) => props.size);
Sized({ size: 3 });
const Named = memo((props: { name: string }) => props.name);
Named({ name: "x" });

const constant = [1, 2] as const;
export const added: number = total(constant, 3, 4) + total(lists[0]) + corner[0];
export const kept: readonly string[] = frozen.list;
lists.push([1]);
export const inside: StyleProp<ViewStyle> = [{ flex: 1 }, false];

declare const raw: unknown;
export const counted: number = validLinks(raw) ? raw.count : plain(1);
export type Kept = Counted;
