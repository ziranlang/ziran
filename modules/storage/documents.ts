import { readDocument, writeDocument } from "ziran";

export function documents(namespace:string) {
  return {
    read:(name:string) => readDocument(namespace,name),
    write:(name:string,text:string) => writeDocument(namespace,name,text),
  };
}
