import { print } from "ziran";

interface Options {
  prefix?: string;
}

class Line {
  constructor(public options: Options) {}

  render(...parts: string[]): string {
    const words: readonly string[] = parts;
    return (this.options.prefix ?? "") + words.join(" ");
  }
}

function requireLine(value: Line | undefined): asserts value is Line {
  if (!value) {
    throw new Error("missing line");
  }
}

function display(make: new (options: Options) => Line, options: Options) {
  const line: Line | undefined = new make(options);
  requireLine(line);
  print(line.render("one", "two"));
}

export function main() {
  display(Line, { prefix: "> " });
  display(Line, {});
}
