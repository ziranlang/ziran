local ocr = require("ocr.ocr")

local result = ocr.recognize(-1)
print(result.state)
print(result.reason)
