import type { Drawn, Launch } from "./surround.ts";
import { read, type listHost } from "./lists-host.ts";

/** Runs an application in the module's registry and reads what it draws. */
export const launchHost =
  (R: any, render: any): Launch =>
  async (key, parameters) => {
    R.AppRegistry.runApplication(key, parameters);
    const nodes = () => read(render(parameters.rootTag));
    nodes();
    const colors = () =>
      nodes().flatMap((node) =>
        [...String(node.props.style ?? "").matchAll(/background-color:([^;]+)/g)].map(
          (match) => match[1].trim()
        )
      );
    return {
      ids: () =>
        nodes()
          .map((node) => node.props.id)
          .filter((id) => typeof id === "string" && !/^rn-/.test(id)),
      grounds: () => [...new Set(colors())]
    };
  };

export const drawnHost =
  (mount: ReturnType<typeof listHost>): Drawn =>
  async (element) => {
    const page = await mount(() => element);
    const ids = page.ids();
    page.close();
    return ids;
  };
