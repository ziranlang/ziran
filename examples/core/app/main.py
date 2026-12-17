import binding as links

print("true" if links.validLinkName("notes.v1") else "false")
edit = links.record(
    "base", "r1",
    "id", "edit",
    "session_id", "row",
    "deleted", False,
    "rounds", [7],
)
print(links.encodeLinkEdit(edit))
