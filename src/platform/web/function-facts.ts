/* What the runner knows about a function it made. The record sits in a private
   field of the function itself, where the program can't see it. A WeakMap would
   hide it as well, but the collector visits its whole table on every run, and
   programs that make many closures spent most of their time there. */
interface Facts {
  // The declared name, kept even if the program changes the public one.
  name: string;
  arity?: number;
  result?: number;
  parameters?: number[];
  // Set for a function the interpreter can pause in: its frame, and the
  // runtime that runs it.
  frame?: (args: any[], suspend: boolean) => Generator<any, any, any>;
  runtime?: object;
  // The function's number, for one without captures.
  id?: number;
}

class Returned {
  constructor(value: object) {
    return value;
  }
}

class Holder extends Returned {
  #facts: Facts;

  constructor(fn: Function, facts: Facts) {
    super(fn);
    this.#facts = facts;
  }

  static read(fn: Holder): Facts | undefined {
    return #facts in fn ? fn.#facts : undefined;
  }
}

export function keepFacts(fn: Function, facts: Facts) {
  new Holder(fn, facts);
}

export function factsOf(value: unknown): Facts | undefined {
  return typeof value === "function" ? Holder.read(value as any) : undefined;
}
