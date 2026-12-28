-- The web pair uses the same Lua 5.1 arithmetic on both players. Shovey
-- operates on integer pairs and returns signed 32-bit values like Lua BitOp.
local flags = {}
local function signed(n)
    return (n + 2147483648) % 4294967296 - 2147483648
end
function flags.band(a, b)
    a, b = a % 4294967296, b % 4294967296
    local result, place = 0, 1
    while a > 0 and b > 0 do
        result = result + (a % 2) * (b % 2) * place
        a, b, place = math.floor(a / 2), math.floor(b / 2), place * 2
    end
    return signed(result)
end
function flags.bor(a, b)
    return signed(a + b - flags.band(a, b))
end
function flags.bxor(a, b)
    return signed(a + b - 2 * flags.band(a, b))
end
function flags.bnot(a)
    return signed(-1 - a)
end
function flags.rshift(a, b)
    return signed(math.floor((a % 4294967296) / 2 ^ (b % 32)))
end
