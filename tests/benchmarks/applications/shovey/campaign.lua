-- The runner supplies the same five game modules and approved boards to both
-- engines. Collect complete checkpoint lines locally, including the saved state.
-- Only their digest and timings leave the temporary package.
local modules = {}
local function resolve(name)
    return assert(modules[name], "Unexpected game dependency " .. name)
end

local checkpoints, phases, outcome = {}, nil, nil
local function collect(line)
    if line:sub(1, 6) == "level " then
        checkpoints[#checkpoints + 1] = line
    elseif line:sub(1, 16) == "replayed phases " then
        assert(not phases)
        phases = line
    else
        assert(not outcome)
        outcome = line
    end
end

-- INSERT GAME MODULES

local lines = {}
local function emit(...)
    local fields = {...}
    for i = 1, #fields do fields[i] = tostring(fields[i]) end
    local line = table.concat(fields, "\t")
    lines[#lines + 1] = line
    print(line)
end

local function campaignTest()
    assert(bit and bit.band, "Shovey requires the Lua bit library")
    local campaign = modules["./levels"].ReadCampaign(approved)
    assert(campaign.count == 175)
    modules["./level_replay"].verifyCampaign(campaign)
    assert(outcome == "replayed 176 levels: 176 won, 0 failed" and #checkpoints == 176 and phases)
    local digest = love.data.hash("sha256", table.concat(checkpoints, "\n"))
    emit("CHECKPOINTS", #checkpoints, love.data.encode("string", "hex", digest))
    emit("PHASES", phases)
end

function love.load()
    love.filesystem.setIdentity("ziran-love-benchmark")
    emit("SAVE", love.filesystem.getSaveDirectory())
    emit("VERSION", love.getVersion())
    emit("ENGINE", jit and jit.version or _VERSION)
    local ok, message = pcall(campaignTest)
    if not ok then emit("ERROR", message) end
    emit("FINISHED", ok and 1 or 0)
    if love.system.getOS() == "Android" then
        assert(love.filesystem.write("results.tsv", table.concat(lines, "\n")))
    end
    love.event.quit(0)
end
