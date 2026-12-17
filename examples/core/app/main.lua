local links = require("../../../modules/app/links.c")

print(links.validLinkName("notes.v1"))
print(links.encodeLinkEdit(table.torecord({
  base = "r1",
  id = "edit",
  session_id = "row",
  deleted = false,
  rounds = table.array(7)
})))
