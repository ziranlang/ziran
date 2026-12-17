import { print } from "ziran";
import { encodeLinkEdit, validLinkName } from "../../../modules/app/links";

print(validLinkName("notes.v1"));
print(
  encodeLinkEdit({
    base: "r1",
    id: "edit",
    session_id: "row",
    deleted: false,
    rounds: [7]
  })
);
