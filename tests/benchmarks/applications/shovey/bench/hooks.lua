-- Shovey full-application benchmark instrumentation.
--
-- Scratch-only files for tests/benchmarks/applications/shovey. The game
-- source, assets, module providers and packaging stay the production ones:
-- the scratch entry is the unmodified original main.lua with this wrapper
-- required around it. The hooks observe timing, inject the scripted key
-- events through the normal event queue exactly like a real keyboard, read
-- the game state for validation and write one samples file into the run's
-- isolated save directory. Both games advance at the same 60 Hz simulation step.

local hooks = {}

-- At 60 Hz the splash fades for 12 frames. Allow one more per startup step
-- because the wall-clock budget can split the ten steps differently on each host.
local TITLE_FRAME = 12 + 10
local FRAME_CAP = 6000        -- recorded frames per run; array stats cover these
local SETTLE_FRAMES = 120     -- result-screen frames kept after the win
local WATCHDOG_FRAMES = 1200  -- abort a waiting phase without progress
local MEMORY_EVERY = 30       -- frames between heap-slot samples
local JANK_MS = 1000 / 30     -- frame intervals below 30 fps count as jank
local KEYS = {[0] = "left", [1] = "up", [2] = "right", [3] = "down"}

local bench
local stock = not love._tao

local function flush()
  pcall(function() io.stdout:flush() end)
end

local function now()
  return love.timer.getTime()
end

local function record(kind, value)
  bench.events[#bench.events + 1] = {
    t = (now() - bench.t0) * 1000,
    kind = kind,
    value = value,
  }
  if kind == "phase" then
    print("BENCH\tPHASE\t" .. tostring(value))
    flush()
  end
end

local function check(id, ok, detail)
  bench.checks[#bench.checks + 1] = {id = id, ok = ok == true, detail = tostring(detail)}
  if not ok then
    print("BENCH\tFAIL\t" .. id .. "\t" .. tostring(detail))
    flush()
  end
end

-- Streaming accumulators over every frame, even beyond the recorded cap.
local function add(total, value)
  total.n = total.n + 1
  total.sum = total.sum + value
  total.sumSq = total.sumSq + value * value
  if not total.min or value < total.min then
    total.min = value
  end
  if not total.max or value > total.max then
    total.max = value
  end
end

local function pushKey(key)
  love.event.push("keypressed", key)
end

local function sampleMemory()
  local ok, kb = pcall(collectgarbage, "count")
  if ok and type(kb) == "number" then
    bench.memory[#bench.memory + 1] = {
      t = (now() - bench.t0) * 1000,
      luaKb = kb,
      -- collectgarbage('count') reports heap slots (64 bytes each) as KB;
      -- an estimate of live ZX values, not allocator bytes.
      slots = not stock and math.floor(kb * 16) or nil,
    }
  end
end

-- Minimal deterministic JSON writer for the samples shape (numbers,
-- strings, booleans, arrays and records with string keys).
local function encode(value)
  local kind = type(value)
  if kind == "number" then
    if value % 1 == 0 and math.abs(value) < 2 ^ 53 then
      return string.format("%d", value)
    end
    return string.format("%.3f", value)
  elseif kind == "string" then
    return string.format("%q", value)
  elseif kind == "boolean" then
    return value and "true" or "false"
  elseif kind == "table" then
    local count = #value
    if count > 0 then
      local items = {}
      for index = 1, count do
        items[index] = encode(value[index])
      end
      return "[" .. table.concat(items, ",") .. "]"
    end
    local items = {}
    for key, item in pairs(value) do
      items[#items + 1] = string.format("%q:", tostring(key)) .. encode(item)
    end
    return "{" .. table.concat(items, ",") .. "}"
  end
  return "null"
end

local function finalize()
  if bench.phase ~= "abort" then
    check("completed", true, tostring(bench.framesTotal) .. " frames")
  end
  local ok, checkpoint = pcall(love.filesystem.read, "local.campaign")
  check("checkpoint-saved", ok and checkpoint ~= nil and checkpoint ~= "",
    tostring(ok and checkpoint and #checkpoint or 0) .. " bytes")
  check("result-screen", bench.resultFrames > 0, tostring(bench.resultFrames))
  check("move-samples", #bench.moves == bench.step, tostring(#bench.moves))
  sampleMemory()
  local game = bench.player.game or {}
  local samples = {
    schema = 1,
    scenario = "classic-level-1",
    entryEvaluationMs = bench.entryEvaluationMs,
    loadMs = bench.loadMs,
    loadParts = bench.loadParts,
    moveTimings = bench.moves,
    resultFrames = bench.resultFrames,
    runtime = stock and "love" or "zx",
    luaJit = stock and jit.version or nil,
    jitEnabled = stock and jit.status() or false,
    solveMs = bench.solveMs,
    firstDrawCompletedMs = bench.firstDrawCompletedMs,
    framesTotal = bench.framesTotal,
    jankFrames = bench.jank,
    jankThresholdMs = JANK_MS,
    frameCap = FRAME_CAP,
    -- Per-frame arrays are microseconds, integers, oldest first. Updates and
    -- draws cover every completed frame; intervalsUs starts at the second
    -- frame because the first draw has no previous completion to measure.
    intervalsUs = bench.intervals,
    updatesUs = bench.updates,
    drawsUs = bench.draws,
    intervalsAll = bench.intervalTotal,
    updatesAll = bench.updateTotal,
    drawsAll = bench.drawTotal,
    memorySamples = bench.memory,
    heapNote = stock and "LuaJIT memory in KiB, excluding the provider VM" or "collectgarbage('count') reports ZX heap slots (64 bytes per slot) as KB; "
      .. "an estimate of live values, not allocator bytes",
    intervalsNote = "draw-completion to draw-completion boundaries, not physical "
      .. "present timestamps; the first frame is excluded",
    events = bench.events,
    checks = bench.checks,
    level = bench.level,
    solutionDigits = bench.solution and #bench.solution or 0,
    moves = game.moves,
    won = game.won == true,
    lost = game.lost == true,
    playerCell = game.player,
  }
  local wrote = love.filesystem.write("bench-samples.json", encode(samples))
  print(string.format("BENCH\tDONE\t%s\t%s", tostring(wrote), tostring(bench.framesTotal)))
  flush()
  bench.phase = "done"
  love.event.quit()
end

-- Deterministic scenario: fresh profile, open the latest level (classic 1),
-- replay the campaign's own authored solution digits as keyboard events and
-- wait for the real win state. Every transition is validated.
local function scenario()
  local player = bench.player
  if player.page == "play" and player.campaignUpdates
      and player.campaignUpdates.choice ~= "on" and player.campaignUpdates.choice ~= "off" then
    -- Answer the real first-run dialog through its normal pointer handlers.
    -- These are queued events inside the private display, not real mouse input.
    local width = math.min(player.width - 24, 480)
    local half = (width - 44) / 2
    local x = (player.width - width) / 2 + 16 + half / 2
    local y = (player.height - 188) / 2 + 142
    love.event.push("mousepressed", x, y, 1, false, 1)
    love.event.push("mousereleased", x, y, 1, false, 1)
    record("dialog", "updates-not-now")
    return
  end
  if player.page == "play" and player.guide and player.guide.next ~= nil
      and not player.game.won then
    pushKey("return")
    record("dialog", "guide-continue")
    return
  end
  if bench.phase == "boot" then
    if player.loaded and bench.framesTotal >= TITLE_FRAME then
      check("campaign-count", player.campaign and player.campaign.count == 175,
        tostring(player.campaign and player.campaign.count))
      check("title-page", player.page == "title", tostring(player.page))
      record("key", "return")
      pushKey("return")
      bench.phase, bench.watch = "await-play", bench.framesTotal
      record("phase", "await-play")
    end
  elseif bench.phase == "await-play" then
    if player.page == "play" and player.game and player.game.level then
      bench.level = player.game.level
      check("fresh-profile-level", bench.level == 1, tostring(bench.level))
      check("updates-declined", player.campaignUpdates.choice == "off",
        tostring(player.campaignUpdates.choice))
      bench.solution = tostring((player.campaign and player.campaign.solutions[bench.level]) or "")
      check("authored-solution", string.match(bench.solution, "^%d+$") ~= nil,
        tostring(#bench.solution) .. " digits")
      bench.solveStart = now()
      bench.step = 0
      bench.phase, bench.watch = "solve", bench.framesTotal
      record("phase", "solve")
    elseif bench.framesTotal - bench.watch > WATCHDOG_FRAMES then
      check("play-opened", false, tostring(player.page))
      bench.phase = "abort"
    end
  elseif bench.phase == "solve" then
    local game = player.game
    if game.won then
      check("level-won", true, "moves=" .. tostring(game.moves))
      check("move-count", game.moves == #bench.solution,
        tostring(game.moves) .. "/" .. tostring(#bench.solution))
      bench.solveMs = (now() - bench.solveStart) * 1000
      bench.wonFrame = bench.framesTotal
      bench.phase, bench.settle = "settle", 0
      record("phase", "settle")
    elseif game.lost then
      check("level-won", false, "lost at move " .. tostring(game.moves))
      bench.phase = "abort"
    elseif player.slide or player.edge then
      -- Mid-animation: the next input waits for the board to settle.
    elseif game.moves ~= bench.step then
      check("move-count", false,
        "moves " .. tostring(game.moves) .. " behind sent digits " .. tostring(bench.step))
      bench.phase = "abort"
    elseif bench.step < #bench.solution then
      bench.step = bench.step + 1
      local key = KEYS[tonumber(string.sub(bench.solution, bench.step, bench.step))]
      record("key", key)
      pushKey(key)
      bench.watch = bench.framesTotal
    elseif bench.framesTotal - bench.watch > WATCHDOG_FRAMES then
      check("level-won", false, "win timeout after the full solution")
      bench.phase = "abort"
    end
  elseif bench.phase == "settle" then
    bench.settle = bench.settle + 1
    if bench.settle >= SETTLE_FRAMES then
      bench.phase = "finish"
    end
  end
end

function hooks.install()
  local boot = BENCH_BOOT
  bench = {
    t0 = now(),
    entryEvaluationMs = boot and boot.t0 and (now() - boot.t0) * 1000 or nil,
    framesTotal = 0,
    jank = 0,
    intervals = {},
    updates = {},
    draws = {},
    intervalTotal = {n = 0, sum = 0, sumSq = 0, min = nil, max = nil},
    updateTotal = {n = 0, sum = 0, sumSq = 0, min = nil, max = nil},
    drawTotal = {n = 0, sum = 0, sumSq = 0, min = nil, max = nil},
    memory = {},
    events = {},
    checks = {},
    phase = "boot",
    step = 0,
    watch = 0,
    settle = 0,
    loadParts = {}, moves = {}, resultFrames = 0,
    player = require("../game/player"),
  }
  -- Time nested operations without changing their inputs or outputs. These
  -- load functions each return a single value. Split JSON by its caller.
  local levels = require("../game/puzzle/levels")
  local json = require("../game/puzzle/json")
  local atlas = require("../game/ui/sprite_atlas")
  local engine = require("../game/puzzle/engine")
  local result = require("../game/play/result_view")
  local campaign, decode, loadAtlas = levels.ReadCampaign, json.decode, atlas.load
  local renderResult = result.draw
  result.draw = function(...)
    bench.resultFrames = bench.resultFrames + 1
    return renderResult(...)
  end
  local function timeDecode(name)
    bench.loadParts[name] = 0
    json.decode = function(...)
      local before = now()
      local value = decode(...)
      bench.loadParts[name] = bench.loadParts[name] + (now() - before) * 1000
      return value
    end
  end
  levels.ReadCampaign = function(...)
    local start = now()
    timeDecode("json")
    local value = campaign(...)
    json.decode = decode
    bench.loadParts.campaign = (now() - start) * 1000
    return value
  end
  atlas.load = function(...)
    local start = now()
    local newImage, imageMs = love.graphics.newImage, 0
    love.graphics.newImage = function(...)
      local before = now()
      local image = newImage(...)
      imageMs = imageMs + (now() - before) * 1000
      return image
    end
    timeDecode("atlasJson")
    local value = loadAtlas(...)
    json.decode = decode
    love.graphics.newImage = newImage
    bench.loadParts.images = imageMs
    bench.loadParts.atlas = (now() - start) * 1000
    return value
  end

  local keypressed, save, write = love.keypressed, engine.ShoveySave, love.filesystem.write
  local move
  local loadBoard = engine.ShoveyLoad
  local encoding = false
  engine.ShoveyLoad = function(...)
    if not encoding then return loadBoard(...) end
    local start = now()
    local ok = loadBoard(...)
    move.reload = move.reload + (now() - start) * 1000
    return ok
  end
  engine.ShoveySave = function(...)
    if not move then return save(...) end
    local start = now()
    encoding = true
    local value = save(...)
    encoding = false
    move.encode = move.encode + (now() - start) * 1000
    move.encodes = move.encodes + 1
    return value
  end
  love.filesystem.write = function(...)
    if not move then return write(...) end
    local start = now()
    local ok, err = write(...)
    move.write = move.write + (now() - start) * 1000
    return ok, err
  end
  love.keypressed = function(key, ...)
    if bench.phase ~= "solve" then return keypressed(key, ...) end
    -- The game saves a step with a later picture, so the move stays open for
    -- its save until the draw that wrote it, or the next key.
    move = {frame = bench.framesTotal + 1, key = key, encode = 0, encodes = 0, reload = 0, write = 0}
    bench.saved = function() if move and move.encodes > 0 then move = nil end end
    local start = now()
    keypressed(key, ...)
    move.total = (now() - start) * 1000
    bench.moves[#bench.moves + 1] = move
  end
  local realLoad = love.load
  local realUpdate = love.update
  local realDraw = love.draw
  local pendingUpdate = 0

  love.load = function(...)
    local start = now()
    if realLoad then
      realLoad(...)
    end
    bench.loadMs = (now() - start) * 1000
  end

  love.update = function(dt, ...)
    local start = now()
    if realUpdate then
      realUpdate(1 / 60, ...)
    end
    local duration = (now() - start) * 1000
    pendingUpdate = duration
    if bench.phase ~= "done" and bench.player.loaded then
      scenario()
    end
    if bench.framesTotal > 0 and bench.framesTotal % MEMORY_EVERY == 0 then
      sampleMemory()
    end
  end

  love.draw = function(...)
    local start = now()
    if realDraw then
      realDraw(...)
    end
    if bench.saved then bench.saved() end
    local duration = (now() - start) * 1000
    local stamp = now()
    bench.framesTotal = bench.framesTotal + 1
    if not bench.firstDrawCompletedMs then
      bench.firstDrawCompletedMs = (stamp - bench.t0) * 1000
      record("phase", "first-draw-completed")
      print(string.format("BENCH\tFIRST_FRAME\t%.3f", bench.firstDrawCompletedMs))
      flush()
    end
    add(bench.drawTotal, duration)
    add(bench.updateTotal, pendingUpdate)
    if bench.framesTotal <= FRAME_CAP then
      bench.updates[bench.framesTotal] = math.floor(pendingUpdate * 1000 + 0.5)
      bench.draws[bench.framesTotal] = math.floor(duration * 1000 + 0.5)
    end
    if bench.lastStamp then
      local interval = (stamp - bench.lastStamp) * 1000
      add(bench.intervalTotal, interval)
      if interval > JANK_MS then
        bench.jank = bench.jank + 1
      end
      if bench.framesTotal <= FRAME_CAP then
        bench.intervals[bench.framesTotal - 1] = math.floor(interval * 1000 + 0.5)
      end
    end
    bench.lastStamp = stamp
    if bench.framesTotal >= FRAME_CAP and bench.phase ~= "finish" then
      check("frame-cap", false, tostring(bench.phase))
      bench.phase = "abort"
    end
    if bench.phase == "finish" or bench.phase == "abort" then
      finalize()
    end
  end
end

return hooks
