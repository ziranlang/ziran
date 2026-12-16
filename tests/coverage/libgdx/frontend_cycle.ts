import { print } from "ziran";

export interface Sequence {
  subSequence(): Text;
}

export type Text = string | Sequence;
export class Custom implements Sequence {
  subSequence(): Text {
    return "á😀";
  }
}

export function main() {
  const value: Text = new Custom().subSequence();
  print(typeof value === "string" ? value : value.subSequence());
}
