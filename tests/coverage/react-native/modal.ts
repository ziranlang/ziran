import { wait, type Case } from "./case.ts";
import { namer, readings, tree } from "./elements.ts";
import type { Page } from "./lists.ts";

/* A dialog: whether it is there, its ground, and what the system tells it. */
export type Dialog = Page & {
  ground: () => string;
  /** How the dialog comes in. */
  moves: () => string;
  tell: (event: "show" | "close") => void;
  turn: () => void;
};
export type MountDialog = (draw: (turn: number) => any) => Promise<Dialog>;

/* Android lays a dialog out by itself, which the recorded host does not. */
const sizes = [
  "offsetLeft",
  "offsetParent",
  "offsetTop",
  ...["Width", "Height"].flatMap((side) =>
    ["client", "offset", "scroll"].map((kind) => kind + side)
  ),
  "getBoundingClientRect",
  "measure",
  "measureInWindow",
  "measureLayout"
];

/** Draws the element in a window that has a size, and answers how to take it away. */
export type Stand = (dialog: any) => Promise<() => void>;

export function modalCases(
  R: any,
  create: any,
  mount: MountDialog,
  stand: Stand = async (dialog) => {
    const page = await mount(() => dialog);
    page.ids();
    await wait(20);
    return page.close;
  }
): Case[] {
  const child = () => create(R.View, { nativeID: "child" });
  const shown = async (props: any) => {
    const page = await mount(() => create(R.Modal, props, child()));
    try {
      return page.ids();
    } finally {
      page.close();
    }
  };
  const grounds: [string, any][] = [
    ["usual", {}],
    ["style", { style: { backgroundColor: "blue" } }],
    ["backdrop", { backdropColor: "red", style: { backgroundColor: "blue" } }],
    ["no backdrop", { backdropColor: null, style: { backgroundColor: "blue" } }],
    ["transparent", { transparent: true, backdropColor: "red" }]
  ];
  const open = async (look: (refs: any) => any) => {
    const refs: any = {};
    const page = await mount(() => tree(create, R, "Modal", refs));
    page.ids();
    await wait(20);
    try {
      return look(refs);
    } finally {
      page.close();
    }
  };
  const sized = async (look: (refs: any) => any) => {
    const refs: any = {};
    const close = await stand(tree(create, R, "Modal", refs));
    try {
      return await look(refs);
    } finally {
      close();
    }
  };
  return [
    ...Object.keys(readings)
      .filter((member) => !sizes.includes(member))
      .map((member) => ({
        id: `ModalInstance.${member}`,
        covers:
          member === "pointerCapture"
            ? ["set", "has", "release"].map(
                (verb) => `ModalInstance.${verb}PointerCapture`
              )
            : [`ModalInstance.${member}`],
        run: () => open((refs) => readings[member](refs, namer(refs)))
      })),
    ...sizes.map((member) => ({
      id: `ModalInstance.${member}`,
      covers: [`ModalInstance.${member}`],
      // It fills the window, and stands beside the views of the page.
      run: () =>
        sized((refs) => {
          const { width, height } = R.Dimensions.get("window"),
            { first, root } = refs;
          const name = (value: any): any =>
            value === width ? "width" : value === height ? "height" : value;
          if (member === "getBoundingClientRect") {
            const box = first.getBoundingClientRect();
            return [box.x, box.y, name(box.width), name(box.height)];
          }
          if (/^measure/.test(member)) {
            const seen: any[] = [];
            const done = (...places: any[]) => seen.push(...places.map(name));
            if (member === "measureLayout") {
              first.measureLayout(first, done);
            } else {
              first[member](done);
            }
            return seen;
          }
          if (member === "offsetParent") {
            return namer(refs)(first.offsetParent);
          }
          // They count from the page's view, which stands elsewhere on each side.
          const { x, y } = root.getBoundingClientRect(),
            from = member === "offsetLeft" ? x : member === "offsetTop" ? y : 0;
          return name(first[member] + from);
        })
    })),
    {
      // ModalHostViewComponentDescriptor.h gives it the size of the window each time.
      id: "ModalInstance.setNativeProps leaves the size of the window",
      covers: ["ModalInstance.setNativeProps"],
      run: () =>
        sized(async ({ first }) => {
          const { width, height } = R.Dimensions.get("window");
          first.setNativeProps({ style: { left: 14, width: 77, height: 41 } });
          await wait(60);
          const box = first.getBoundingClientRect();
          return [box.x, box.y, box.width === width, box.height === height];
        })
    },
    {
      id: "Modal comes in",
      covers: ["ModalProps.animationType", "ModalBaseProps.animationType"],
      run: async () => {
        const seen: string[] = [];
        for (const animationType of ["none", "slide", "fade", undefined]) {
          const page = await mount(() => create(R.Modal, { animationType }, child()));
          page.ids();
          seen.push(page.moves());
          page.close();
        }
        return seen;
      }
    },
    {
      id: "Modal visibility",
      covers: ["ModalProps.visible", "ModalProps.children"],
      run: async () => [
        await shown({}),
        await shown({ visible: true }),
        await shown({ visible: false })
      ]
    },
    {
      id: "Modal ground",
      covers: ["ModalProps.backdropColor", "ModalProps.transparent"],
      run: async () => {
        const result: any[] = [];
        for (const [name, props] of grounds) {
          const page = await mount(() => create(R.Modal, props, child()));
          result.push([name, page.ground()]);
          page.close();
        }
        return result;
      }
    },
    {
      id: "Modal events",
      covers: [
        "ModalProps.onShow",
        "ModalProps.onRequestClose",
        "ModalProps.onDismiss"
      ],
      run: async () => {
        const log: any[] = [];
        const page = await mount((turn) =>
          create(
            R.Modal,
            {
              visible: turn === 0,
              onShow: () => log.push("show"),
              onRequestClose: () => log.push("close"),
              onDismiss: () => log.push("dismiss")
            },
            child()
          )
        );
        page.ids();
        await wait(20);
        page.tell("show");
        page.tell("close");
        page.turn();
        await wait(50);
        log.push(page.ids());
        page.close();
        return log;
      }
    }
  ];
}
