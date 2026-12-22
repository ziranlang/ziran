export type Case = {
  id: string;
  /** Inventory names that the case checks. */
  covers: string[];
  run: () => any;
};

export const wait = (ms: number) =>
  new Promise((done: any) => setTimeout(() => done(true), ms));

export const fails = (action: () => any) => {
  try {
    action();
    return "ran";
  } catch (error: any) {
    return String(error.message);
  }
};

// Undefined values and functions have no JSON form. Key order is not compared.
const plain = (value: any): any => {
  if (Array.isArray(value)) {
    return value.map(plain);
  }
  if (value && typeof value === "object") {
    const keys = Object.keys(value).sort();
    return Object.fromEntries(keys.map((key: any) => [key, plain(value[key])]));
  }
  return value === undefined
    ? "undefined"
    : typeof value === "function"
      ? "function"
      : value;
};

export const measure = async (cases: Case[], report: (line: string) => void) => {
  for (const item of cases) {
    let text = "";
    try {
      text = JSON.stringify(plain(await item.run()));
    } catch (error: any) {
      text = "failed: " + String(error?.message ?? error);
    }
    report("case " + JSON.stringify([item.id, text]));
  }
  report("complete");
};
