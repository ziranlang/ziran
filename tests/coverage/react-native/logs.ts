import { wait, type Case } from "./case.ts";

/* What a developer sees of warnings and errors in the application. */
export type Notice = {
  level: "warn" | "error";
  title: string;
  text: string;
  /** The calls that led there and the components around, a line each. */
  stack: string[];
  componentStack: string[];
};
export type Logs = {
  /** The newest warning and the newest error, each with the number of its level. */
  notices: () => (Notice & { total: number })[];
  /** The log that opened by itself. */
  opened: () => Notice | null;
  close: () => void;
};

const stack = `Error: gone
    at load (/app/data.js:3:14)
    at /app/index.js:20:5`;
const frames = [
  { methodName: "load", file: "/app/data.js", lineNumber: 3, column: 14 },
  { methodName: "main", file: "/app/index.js", lineNumber: null, column: null }
];
const parts = `
    at Row (/app/row.js:7:9)
    at List`;
const message = (content: string) => ({ content, substitutions: [] });

export function logCases(R: any, watch: () => Logs): Case[] {
  const watched = async (run: (look: () => Promise<any>) => any) => {
    const L = R.LogBox;
    L.install();
    L.clearAllLogs();
    L.ignoreAllLogs(false);
    const logs = watch();
    try {
      return await run(async () => {
        await wait(30);
        return [logs.notices(), logs.opened()];
      });
    } finally {
      L.clearAllLogs();
      logs.close();
    }
  };
  const all = (owner: string, names: string) =>
    names.split(" ").map((name) => `${owner}.${name}`);
  const add = (level: string, text: string, more: any = {}) =>
    R.LogBox.addLog({
      level,
      category: text,
      message: message(text),
      componentStack: [],
      stack,
      ...more
    });
  /** What RUN returns and the errors that reach the handler. */
  const guarded = (run: (E: any, seen: any[]) => any) => {
    const E = R.ErrorUtils,
      seen: any[] = [],
      before = E.getGlobalHandler();
    E.setGlobalHandler((error: any, fatal: boolean) =>
      seen.push([error?.message ?? error, fatal])
    );
    try {
      const result = run(E, seen);
      return [result, seen];
    } finally {
      E.setGlobalHandler(before);
    }
  };
  const texts = async (look: () => Promise<any>) =>
    (await look())[0].map(({ level, text, total }: any) => [level, text, total]);
  return [
    {
      id: "LogBox.addLog shows the newest warning and error",
      covers: [
        "LogBox.addLog",
        ...all("LogData", "category componentStack level message stack")
      ],
      run: () =>
        watched(async (look) => {
          const seen: any[] = [await look()];
          add("warn", "first");
          add("warn", "second", { stack: "run@/app/a.js:4:5\n/app/b.js:6:7" });
          seen.push(await look());
          add("error", "third", {
            componentStack: [
              {
                content: "Row",
                location: { row: 7, column: 9 },
                fileName: "/app/row.js"
              },
              {
                content: "List",
                location: { row: 1, column: 2 },
                fileName: "/app/list.js"
              }
            ]
          });
          seen.push(await look());
          // Logs of one kind are one log, with the words of the first.
          add("error", "other words", { category: "third" });
          add("error", "own frames", { componentStack: frames.slice(0, 1) });
          return [...seen, await look()];
        })
    },
    {
      id: "LogBox.addConsoleLog fills in the words",
      covers: ["LogBox.addConsoleLog"],
      run: () =>
        watched(async (look) => {
          const L = R.LogBox,
            seen: any[] = [];
          const say = async (...args: any[]) => {
            L.addConsoleLog(...args);
            const [[notice]] = await look();
            seen.push([notice.text, notice.total, notice.componentStack]);
          };
          await say("warn", "Hello %s and %s", "you", { a: [1, null] }, 7, true);
          await say("warn", "Hello %s and %s", "others", { a: [1, null] }, 7, true);
          await say("warn", "Few %s %s", 3);
          await say("warn", new TypeError("wrong"), null, undefined);
          await say("warn", "Each child needs a key.%s", parts);
          await say("warn", "Trace %s", "inside:" + parts, "after");
          L.clearAllLogs();
          L.addConsoleLog("error", "an error");
          return [...seen, await texts(look)];
        })
    },
    {
      id: "LogBox.addException shows a caught error and opens an uncaught one",
      covers: [
        "LogBox.addException",
        ...all(
          "ExtendedExceptionData",
          "componentStack extraData id isComponentError isFatal message name originalMessage stack"
        )
      ],
      run: async () => {
        const error = {
          message: "Error: gone",
          originalMessage: "gone",
          name: "Error",
          componentStack: null,
          stack: frames,
          id: 3,
          isFatal: false,
          isComponentError: false,
          extraData: { some: "thing" }
        };
        const seen: any[] = [];
        const variants: any[] = [
          {},
          { componentStack: parts },
          { isFatal: true, componentStack: parts },
          { isComponentError: true },
          { originalMessage: null, id: 9, name: "TypeError", extraData: {} },
          { originalMessage: `broken${parts}` }
        ];
        for (const more of variants) {
          seen.push(
            await watched(async (look) => {
              R.LogBox.addException({ ...error, ...more });
              // An uncaught error waits up to a second for its trace.
              await wait(more.isFatal || more.isComponentError ? 1100 : 0);
              return look();
            })
          );
        }
        return seen;
      }
    },
    {
      id: "LogBox leaves out what it shall ignore",
      covers: all("LogBox", "ignoreLogs ignoreAllLogs clearAllLogs uninstall"),
      run: () =>
        watched(async (look) => {
          const L = R.LogBox,
            seen: any[] = [];
          add("warn", "keep this");
          add("warn", "a boring one");
          seen.push(await texts(look));
          L.ignoreLogs(["boring", /^dull \d+$/]);
          seen.push(await texts(look));
          add("warn", "dull 12");
          add("warn", "dull words");
          L.addConsoleLog("warn", "%s one", "boring");
          seen.push(await texts(look));
          L.ignoreAllLogs();
          add("error", "silent");
          seen.push(await texts(look));
          L.ignoreAllLogs(false);
          seen.push(await texts(look));
          L.uninstall();
          add("error", "not installed");
          seen.push(await texts(look));
          L.install();
          L.clearAllLogs();
          return [...seen, await texts(look)];
        })
    },
    {
      id: "ErrorUtils gives errors to the handler that a program sets",
      covers: all(
        "ErrorUtils",
        "getGlobalHandler setGlobalHandler reportError reportFatalError"
      ).concat("ErrorUtils"),
      run: () =>
        guarded((E, seen) => {
          const own = E.getGlobalHandler();
          E.reportError("plain");
          E.reportFatalError(new Error("worse"));
          E.setGlobalHandler((error: any) => seen.push(["other", error]));
          E.reportError("later");
          return [typeof own, E.getGlobalHandler() === own];
        })
    },
    {
      id: "ErrorUtils.applyWithGuard keeps what a function throws",
      covers: all("ErrorUtils", "applyWithGuard applyWithGuardIfNeeded inGuard"),
      run: () =>
        guarded((E) => {
          function sum(this: any, a: number, b: number) {
            return [this.base + a + b, E.inGuard()];
          }
          const fail = () => {
            throw new Error("inside");
          };
          const own = { base: 10 };
          const results: any[] = [
            E.inGuard(),
            E.applyWithGuard(sum, own, [1, 2]),
            E.applyWithGuard(() => "alone"),
            E.applyWithGuard(fail, null, []),
            E.applyWithGuardIfNeeded(sum, own, [3, 4]),
            E.applyWithGuard(() => E.applyWithGuardIfNeeded(sum, own, [5, 6])),
            E.applyWithGuard(() => [E.applyWithGuardIfNeeded(fail), "not reached"]),
            E.inGuard()
          ];
          E.setGlobalHandler((error: any) => {
            throw new Error(`again ${error.message}`);
          });
          try {
            E.applyWithGuard(fail);
          } catch (error: any) {
            results.push(error.message, E.inGuard());
          }
          return results;
        })
    },
    {
      id: "ErrorUtils.guard makes a function that never throws",
      covers: ["ErrorUtils.guard"],
      run: () =>
        guarded((E) => {
          function told(this: any, ...args: any[]) {
            if (!args.length) {
              throw new Error("nothing given");
            }
            return [this?.name ?? null, ...args];
          }
          const free = E.guard(told, "free"),
            bound = E.guard(told, null, { name: "bound" }),
            holder = { name: "holder", free, bound };
          return [
            free("a"),
            holder.free("b", 1),
            holder.bound("c"),
            free(),
            holder.bound(),
            E.inGuard()
          ];
        })
    }
  ];
}

/** Reads what the module asks of the phone. */
export function logHost(R: any): () => Logs {
  return () => {
    const phone = R.NativeModules.LogBox,
      update = phone.update;
    let shown: any[] = [],
      full: any = null;
    phone.update = (notices: any[], opened: any) => {
      shown = notices;
      if (opened) {
        const { total, ...log } = opened;
        full = log;
      }
    };
    return {
      notices: () => shown,
      opened: () => full,
      close: () => {
        phone.update = update;
      }
    };
  };
}
