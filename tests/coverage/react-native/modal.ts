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

export function modalCases(R: any, create: any, mount: MountDialog): Case[] {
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
