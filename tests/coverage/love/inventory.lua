package.path = arg[1] .. "/?.lua;" .. package.path
local api = require("love_api")
assert(api.version == "11.5")
local function entries(items, category, prefix, method)
    for _, item in ipairs(items or {}) do
        local name = prefix .. item.name
        print(category .. "\t" .. name .. "\t" .. name)
    end
end
local function types(items, category)
    for _, item in ipairs(items or {}) do
        print(category .. " types\t" .. item.name .. "\t" .. item.name)
        entries(item.functions, category .. " methods", item.name .. ":")
    end
end
local function enums(items, category)
    for _, item in ipairs(items or {}) do
        print(category .. " enum types\t" .. item.name .. "\t" .. item.name)
        for _, value in ipairs(item.constants or {}) do
            print(category .. " enums\t" .. item.name .. "/" .. value.name .. "\t" .. item.name)
        end
    end
end
entries(api.functions, "core functions", "love.")
entries(api.callbacks, "callbacks", "love.")
types(api.types, "core")
enums(api.enums, "core")
for _, module in ipairs(api.modules) do
    local name = module.name:gsub("^love%.", ""):lower()
    print("modules\tlove." .. name .. "\tlove." .. name)
    entries(module.functions, name .. " functions", "love." .. name .. ".")
    types(module.types, name)
    enums(module.enums, name)
end
