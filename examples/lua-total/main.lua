local function total(t)
    local s = 0
    for _, v in ipairs(t) do
        s = s + v
    end
    return s
end

print("sum: " .. total({2, 3, 5}))
print("count: " .. #{"a", "b"})
