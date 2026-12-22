import type { ImageHandle } from "ziran";

type Frame = NonNullable<JSX.RuntimeAttributes["onFrame"]>;
type Update = Exclude<ReturnType<Frame>, boolean | void>;
declare const image: ImageHandle;

// Preserve every existing return contract, with and without scheduling metadata.
export const existing: Frame[] = [
  () => false,
  () => true,
  () => {},
  () => image,
  () => ({ bindings: true }),
  () => ({ scene: true }),
  () => ({ scrollY: 12 }),
  () => ({ offsetX: 1, offsetY: 2 }),
  () => ({ offsetX: 1, offsetY: 2, source: image })
];
export const scheduled: Frame[] = [
  (time) => ({ nextFrame: time + 100 }),
  (time) => ({ bindings: true, nextFrame: time + 100 }),
  (time) => ({ scene: true, nextFrame: time + 100 }),
  (time) => ({ scrollY: 12, nextFrame: time + 100 }),
  (time) => ({ offsetX: 1, offsetY: 2, nextFrame: time + 100 }),
  (time) => ({ offsetX: 1, offsetY: 2, source: image, nextFrame: time + 100 }),
  (time) => ({ ...image, nextFrame: time + 100 }),
  (time) => (time > 0 ? { bindings: true, nextFrame: time + 100 } : false),
  () => ({ bindings: true, nextFrame: undefined }),
  (time) => ({ nextFrame: time + 100, prepare: () => () => {} })
];

export const views = (
  <main onFrame={(time) => ({ nextFrame: time + 100 })}>
    <div onFrame={(time) => ({ bindings: true, nextFrame: time + 100 })} />
    <div onFrame={(time) => time > 0 || { nextFrame: time + 100 }} />
  </main>
);

// A pure-deadline alternative must not admit malformed retained updates.
// @ts-expect-error A deadline is numeric.
export const stringDeadline: Frame = () => ({ nextFrame: "100" });
// @ts-expect-error Null is not a deadline.
export const nullDeadline: Frame = () => ({ nextFrame: null });
// @ts-expect-error Undefined alone does not promise a deadline.
export const absentDeadline: Frame = () => ({ nextFrame: undefined });
// @ts-expect-error Bindings require true, even with a valid deadline.
export const falseBindings: Frame = () => ({ bindings: false, nextFrame: 100 });
// @ts-expect-error Scene updates require true.
export const falseScene: Frame = () => ({ scene: false, nextFrame: 100 });
// @ts-expect-error A page built ahead needs a way back.
export const oneWay: Frame = () => ({ nextFrame: 100, prepare: () => {} });
// @ts-expect-error A scroll position is numeric.
export const stringScroll: Frame = () => ({ scrollY: "12", nextFrame: 100 });
// @ts-expect-error Both image offsets are required together.
export const missingY: Frame = () => ({ offsetX: 1, nextFrame: 100 });
// @ts-expect-error Both image offsets are required together.
export const missingX: Frame = () => ({ offsetY: 1, nextFrame: 100 });
// @ts-expect-error Offsets are numeric.
export const stringOffset: Frame = () => ({ offsetX: "1", offsetY: 2, nextFrame: 100 });
// @ts-expect-error A source requires the image-offset update shape.
export const sourceOnly: Frame = () => ({ source: image, nextFrame: 100 });
// @ts-expect-error A live image source is not a string URL.
export const stringSource: Frame = () => ({
  offsetX: 1,
  offsetY: 2,
  source: "x",
  nextFrame: 100
});
// @ts-expect-error An image handle still requires its mime field.
export const incompleteImage: Frame = () => ({ __ziranImage: 1, nextFrame: 100 });
// @ts-expect-error Metadata does not weaken a retained update's deadline type.
export const badRetained: Frame = () => ({ bindings: true, nextFrame: "100" });
// @ts-expect-error An empty object is not an update.
export const empty: Frame = () => ({});
// @ts-expect-error Unknown object shapes remain invalid.
export const unknownShape: Frame = () => ({ surprise: true });
// @ts-expect-error Callbacks are synchronous.
export const promise: Frame = async (time) => ({ nextFrame: time + 100 });
// @ts-expect-error Ordinary numeric returns are not frame updates.
export const numeric: Frame = () => 100;
// @ts-expect-error Object literals reject unknown scheduling keys.
export const typo: Update = { nextFrame: 100, nextFrames: 200 };
// @ts-expect-error JSX checks the actual callback return too.
export const invalidView = <div onFrame={() => ({ nextFrame: "100" })} />;
