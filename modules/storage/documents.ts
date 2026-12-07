import { readDocument, writeDocument } from "ziran";

export interface DocumentStorage {
  read: (name:string) => {ok:boolean; missing:boolean; text:string};
  write: (name:string,text:string) => boolean;
}

export function documents(namespace:string): DocumentStorage {
  return {
    read:(name:string) => readDocument(namespace,name),
    write:(name:string,text:string) => writeDocument(namespace,name,text),
  };
}
