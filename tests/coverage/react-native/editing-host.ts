import { editor, editingID, editingTag } from "./editing.ts";
import { resolve } from "./event-host.ts";

export function editingHost(R: any, create: any, render: any) {
  return (name: string) => {
    const log: any[] = [];
    const registry = R.AppRegistry,
      rootTag = editingTag(name),
      id = editingID(name);
    registry.registerComponent(id, () => () => editor(R, create, name, log));
    registry.runApplication(id, { rootTag });
    try {
      const props = resolve(render(rootTag), id);
      if (name === "TextInput") {
        props.onKeyDown({ key: "z" });
        props.onInput("quiz");
        props.onSelectionChange({ anchor: 4, caret: 1 });
        props.onKeyDown({ key: "Enter" });
        props.onBlur("quiz");
      } else if (name === "Switch") {
        props.onClick({});
      } else {
        const currentTarget = {
          scrollLeft: 5,
          scrollTop: 14,
          scrollWidth: 360,
          scrollHeight: 800,
          clientWidth: 180,
          clientHeight: 190
        };
        const packet = { currentTarget, element: props, velocityX: 3, velocityY: 7 };
        props.onScrollPhase({ ...packet, phase: "drag" });
        currentTarget.scrollTop = 40;
        props.onScroll(packet);
        for (const phase of ["release", "glide", "rest"]) {
          props.onScrollPhase({ ...packet, phase });
        }
      }
      return log;
    } finally {
      registry.unmountApplicationComponentAtRootTag(rootTag);
    }
  };
}
