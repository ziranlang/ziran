import { wait, type Case } from "./case.ts";
import type { Page } from "./lists.ts";

/* A dialog: whether it is there, its ground, and what the system tells it. */
export type Dialog = Page & {
  ground: () => string;
  tell: (event: "show" | "close") => void;
  turn: () => void;
};
export type MountDialog = (draw: (turn: number) => any) => Promise<Dialog>;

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
  return [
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
