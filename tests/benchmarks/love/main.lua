-- One ordinary LÖVE entry point, packaged unchanged for both runtimes.
local graphics = love.graphics
local cases = {}

local function benchmark(group, name, work, run, expected, webgl_batch)
    cases[#cases + 1] = {
        group = group,
        name = name,
        work = work,
        run = run,
        expected = expected,
        webgl_batch = webgl_batch
    }
end

benchmark("Lua", "Numeric loop", "100,000 modular arithmetic steps", function()
    local sum = 0
    for i = 1, 100000 do
        sum = sum + (3 * i + 7) % 97
    end
    return sum
end, 4799962, 64)

benchmark("Lua", "Entity updates", "256 moving objects over 120 ticks", function()
    local entities = {}
    for i = 1, 256 do
        entities[i] = {x = i, y = -i, vx = 3, vy = 5}
    end
    for tick = 1, 120 do
        for i = 1, #entities do
            local item = entities[i]
            item.x = item.x + item.vx
            item.y = item.y + item.vy
        end
    end
    local sum = 0
    for i = 1, #entities do
        sum = sum + entities[i].x + entities[i].y
    end
    return sum
end, 256 * 120 * 8)

benchmark("Lua", "Draw order", "Sort 4,096 shuffled depth keys", function()
    local depths = {}
    for i = 1, 4096 do
        depths[i] = (i * 997) % 4096
    end
    table.sort(depths)
    for i = 1, 4096 do
        if depths[i] ~= i - 1 then return false end
    end
    return true
end, true)

benchmark("Lua", "Dialogue assembly", "Join 4,096 alternating text fragments", function()
    local words = {}
    for i = 1, 4096 do
        words[i] = i % 2 == 1 and "hello " or "world!\n"
    end
    return table.concat(words)
end, string.rep("hello world!\n", 2048))

benchmark("Simulation", "Camera transform", "Transform 10,000 world coordinates", function()
    local camera = love.math.newTransform(10, -5, 0, 2, 3)
    local sum = 0
    for i = 1, 10000 do
        local x, y = camera:transformPoint(i, -i)
        sum = sum + x + y
    end
    return sum
end, 5 * 10000 - 10000 * 10001 / 2)

benchmark("Simulation", "Path sampling", "Evaluate 8,192 points on a quadratic Bézier", function()
    local curve = love.math.newBezierCurve(0, 0, 1, 2, 2, 0)
    local sum = 0
    for i = 0, 8191 do
        local x, y = curve:evaluate((i % 256) / 256)
        sum = sum + x + y
    end
    return sum
end, 32 * (255 + 4 * (255 / 2 - 255 * 511 / (6 * 256))))

benchmark("Simulation", "Rigid bodies", "32 separated circles over 120 physics steps", function()
    local world = love.physics.newWorld(0, 0, false)
    local bodies = {}
    for i = 1, 32 do
        local body = love.physics.newBody(world, 0, 10 * i, "dynamic")
        love.physics.newFixture(body, love.physics.newCircleShape(2))
        body:setLinearVelocity(30, 0)
        bodies[i] = body
    end
    for step = 1, 120 do world:update(1 / 60) end
    for i = 1, #bodies do
        local x, y = bodies[i]:getPosition()
        if math.abs(x - 60) > 0.001 or math.abs(y - 10 * i) > 0.001 then return false end
    end
    world:destroy()
    return true
end, true)

benchmark("Simulation", "Contact detection", "Step 16 overlapping sensor pairs over 60 ticks", function()
    local world = love.physics.newWorld(0, 0, false)
    for i = 1, 16 do
        local fixed = love.physics.newBody(world, i * 30, 0, "static")
        local moving = love.physics.newBody(world, i * 30, 3, "dynamic")
        love.physics.newFixture(fixed, love.physics.newCircleShape(3)):setSensor(true)
        love.physics.newFixture(moving, love.physics.newCircleShape(3))
    end
    for tick = 1, 60 do world:update(1 / 60) end
    local count = world:getContactCount()
    world:destroy()
    return count
end, 16)

benchmark("Simulation", "Event dispatch", "Push and drain 64 queues of 32 game events", function()
    local count = 0
    love.event.clear()
    for tick = 1, 64 do
        for i = 1, 32 do love.event.push("score", tick, i) end
        for name, step, index in love.event.poll() do
            if name ~= "score" or step ~= tick or index ~= count % 32 + 1 then return false end
            count = count + 1
        end
    end
    return count
end, 2048)

local data = love.data
local payload = string.rep("0123456789abcdef", 4096)
benchmark("Data", "SHA-256", "Hash 16 blocks of 64 KiB", function()
    local digest
    for i = 1, 16 do
        digest = data.hash("sha256", payload)
    end
    return data.encode("string", "hex", digest)
end, "d8b2af1c85cdb4588e978aed5875e12cbfd20f68009823cf914b40cf41d8e4ce")

benchmark("Data", "Base64", "Encode and decode 8 blocks of 64 KiB", function()
    for i = 1, 8 do
        local encoded = data.encode("string", "base64", payload)
        if data.decode("string", "base64", encoded) ~= payload then return false end
    end
    return true
end, true)

for _, algorithm in ipairs({"zlib", "lz4"}) do
    local format = algorithm
    benchmark("Data", format .. " compression", "Compress and restore 8 repeating blocks of 64 KiB", function()
        for i = 1, 8 do
            local compressed = data.compress("string", format, payload)
            assert(#compressed < #payload, "repeating block did not shrink")
            if data.decompress("string", format, compressed) ~= payload then return false end
        end
        return true
    end, true)
end

benchmark("Data", "Packet encoding", "Pack and unpack 2,048 little-endian records", function()
    for i = 1, 2048 do
        local packet = data.pack("string", "<I4i4f", i, -i, i / 2)
        local id, x, y, nextByte = data.unpack("<I4i4f", packet)
        if id ~= i or x ~= -i or y ~= i / 2 or nextByte ~= 13 then return false end
    end
    return true
end, true)

benchmark("Data", "Save and reload", "Write, read and remove 8 local 64 KiB saves", function()
    local fs = love.filesystem
    for i = 1, 8 do
        assert(fs.write("benchmark.sav", payload))
        if fs.read("benchmark.sav") ~= payload then return false end
        assert(fs.remove("benchmark.sav"))
    end
    return true
end, true)

benchmark("Media", "PCM samples", "Write and read 8,192 mono 16-bit samples", function()
    local pcm = love.sound.newSoundData(8192, 44100, 16, 1)
    for i = 0, 8191 do pcm:setSample(i, (i % 2) - 0.5) end
    for i = 0, 8191 do
        if math.abs(pcm:getSample(i) - ((i % 2) - 0.5)) > 0.00004 then return false end
    end
    return true
end, true)

local white = string.char(255, 255, 255, 255)
local black = string.char(0, 0, 0, 255)
local frame = string.rep(white, 256 * 256)
benchmark("Media", "Pixel shading", "Set and read every pixel of a 96 × 96 checkerboard", function()
    local image = love.image.newImageData(96, 96)
    local sum = 0
    for y = 0, 95 do
        for x = 0, 95 do
            local red = (x + y) % 2
            image:setPixel(x, y, red, 0, 1 - red, 1)
            sum = sum + image:getPixel(x, y)
        end
    end
    return sum
end, 96 * 96 / 2)

benchmark("Media", "Image copying", "Paste 64 RGBA tiles into a 512 × 512 image", function()
    local source = love.image.newImageData(64, 64, "rgba8", string.rep(white, 64 * 64))
    local target = love.image.newImageData(512, 512)
    for i = 0, 63 do
        target:paste(source, (i % 8) * 64, math.floor(i / 8) * 64, 0, 0, 64, 64)
    end
    return target:getString()
end, string.rep(frame, 4))

local stripes = string.rep(white .. black, 128 * 128 / 2)
benchmark("Media", "PNG round trip", "Encode and decode 128 × 128 RGBA stripes in memory", function()
    local image = love.image.newImageData(128, 128, "rgba8", stripes)
    local encoded = image:encode("png")
    return love.image.newImageData(encoded):getString()
end, stripes)

benchmark("Media", "Pixel callbacks", "Invert an RGBA image with 16,384 mapPixel calls", function()
    local image = love.image.newImageData(128, 128, "rgba8", stripes)
    image:mapPixel(function(x, y, r, g, b, a) return 1 - r, 1 - g, 1 - b, a end)
    return image:getString()
end, string.rep(black .. white, 128 * 128 / 2))

-- Read back every canvas so the measurement includes completion of rendering.
local function render(draw)
    local canvas = graphics.newCanvas(256, 256, {dpiscale = 1})
    graphics.setCanvas(canvas)
    graphics.clear(0, 0, 0, 1)
    graphics.setColor(1, 1, 1, 1)
    draw()
    graphics.setCanvas()
    -- Canvas storage can be RGBA4 on WebGL 1. Convert through the public API
    -- on every runtime before comparing all four bytes of every pixel.
    local rgba8 = love.image.newImageData(256, 256, "rgba8")
    rgba8:paste(canvas:newImageData(), 0, 0, 0, 0, 256, 256)
    local pixels = rgba8:getString()
    if #pixels ~= #frame then
        error("expected 262144 RGBA8 bytes, read " .. #pixels)
    end
    return pixels
end

benchmark("Rendering", "Tiled geometry", "Fill 1,024 rectangles and read back the canvas", function()
    return render(function()
        for i = 0, 1023 do
            graphics.rectangle("fill", (i % 32) * 8, math.floor(i / 32) * 8, 8, 8)
        end
    end)
end, frame)

local function tile()
    return graphics.newImage(love.image.newImageData(8, 8, "rgba8", string.rep(white, 64)))
end

benchmark("Rendering", "Sprite draws", "Draw 1,024 textured tiles and read back the canvas", function()
    local texture = tile()
    return render(function()
        for i = 0, 1023 do
            graphics.draw(texture, (i % 32) * 8, math.floor(i / 32) * 8)
        end
    end)
end, frame)

benchmark("Rendering", "Sprite batch", "Build and draw a 1,024-sprite batch with readback", function()
    local batch = graphics.newSpriteBatch(tile(), 1024)
    for i = 0, 1023 do
        batch:add((i % 32) * 8, math.floor(i / 32) * 8)
    end
    return render(function() graphics.draw(batch) end)
end, frame)

benchmark("Rendering", "Scrolling scene", "Move and render 256 sprites over 8 frames with readback", function()
    local texture = tile()
    local offsets = {}
    for i = 1, 256 do offsets[i] = ((i - 1) % 16) * 8 end
    for tick = 1, 8 do
        local pixels = render(function()
            for i = 1, 256 do
                offsets[i] = offsets[i] + 8
                graphics.draw(texture, offsets[i], math.floor((i - 1) / 16) * 8)
            end
        end)
        local row = string.rep(black, tick * 8) .. string.rep(white, 128) .. string.rep(black, 128 - tick * 8)
        if pixels ~= string.rep(row, 128) .. string.rep(black, 128 * 256) then return false end
    end
    return true
end, true)

local function sample(case, batch)
    if batch == 1 then
        local start = love.timer.getTime()
        local actual = case.run()
        local elapsed = love.timer.getTime() - start
        assert(actual == case.expected, "incorrect output")
        assert(elapsed > 0, "invalid timer interval")
        return string.format("%.9f", elapsed * 1000)
    end
    local results = {}
    for i = 1, batch do results[i] = false end
    local start = love.timer.getTime()
    for i = 1, batch do
        results[i] = case.run()
    end
    local elapsed = love.timer.getTime() - start
    for i = 1, batch do
        assert(results[i] == case.expected, "incorrect output")
    end
    assert(elapsed > 0, "invalid timer interval")
    return string.format("%.9f", (elapsed / batch) * 1000)
end

-- Keep a complete line together on hosts that log each print separately.
-- Android NativeActivity has no readable stdout, so also save the finished run.
local lines = {}
local function emit(...)
    local fields = {...}
    for i = 1, #fields do fields[i] = tostring(fields[i]) end
    local line = table.concat(fields, "\t")
    lines[#lines + 1] = line
    print(line)
end

function love.load()
    love.filesystem.setIdentity("ziran-love-benchmark")
    emit("SAVE", love.filesystem.getSaveDirectory())
    local renderer_name, renderer_version, renderer_vendor, renderer_device = graphics.getRendererInfo()
    emit("RENDERER", renderer_name, renderer_version, renderer_vendor, renderer_device)
    emit("VERSION", love.getVersion())
    emit("ENGINE", jit and jit.version or _VERSION)
    local webgl = tostring(renderer_version):find("WebGL", 1, true) ~= nil
        or tostring(renderer_device):find("WebGL", 1, true) ~= nil
    for _, case in ipairs(cases) do
        local batch = (webgl and case.webgl_batch) or 1
        local work = batch > 1
            and string.format("%s (%d-call batch, per call)", case.work, batch)
            or case.work
        local samples = {}
        for iteration = 1, 7 do
            local ok, result = pcall(sample, case, batch)
            if not ok then
                graphics.setCanvas()
                emit("ERROR", case.group, case.name, work, tostring(result):gsub("[\r\n\t]", " ") .. "")
                break
            end
            if iteration > 2 then samples[#samples + 1] = result end
        end
        if #samples == 5 then
            emit("RESULT", case.group, case.name, work, table.concat(samples, "\t"))
        end
    end
    emit("FINISHED", #cases)
    if love.system.getOS() == "Android" then
        assert(love.filesystem.write("results.tsv", table.concat(lines, "\n")))
    end
    love.event.quit(0)
end
