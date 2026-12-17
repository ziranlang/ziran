local zlib = require("zip.zlib")

local packed = zlib.gzipSync(table.array(0, 255, 65, 66), table.torecord({ level = 6 }))
local original = zlib.gunzipSync(packed, table.torecord({ maxOutputLength = 4 }))
print(#original)
print(original[2])
