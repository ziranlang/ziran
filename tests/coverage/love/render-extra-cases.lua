local g = love.graphics

local function test(id, feature, fn)
    g.setCanvas()
    g.reset()
    local ok, detail = pcall(fn)
    g.setCanvas()
    g.reset()
    detail = ok and "" or tostring(detail):gsub("[\r\n\t]", " ")
    print("LOVE_CASE\t" .. id .. "\t" .. feature .. "\t" .. (ok and "pass" or "fail") .. "\t" .. detail)
end

local function near(value, expected, tolerance)
    assert(math.abs(value - expected) <= (tolerance or 1.1 / 255), tostring(value) .. " != " .. tostring(expected))
end

local function sample(data, x, y, r, g, b, a, tolerance)
    local ar, ag, ab, aa = data:getPixel(x, y)
    near(ar, r, tolerance)
    near(ag, g, tolerance)
    near(ab, b, tolerance)
    near(aa, a, tolerance)
end

local function fill()
    g.rectangle("fill", 0, 0, 24, 24)
end

local function render(fn)
    local canvas = g.newCanvas(24, 24)
    canvas:renderTo(function()
        g.clear(0, 0, 0, 0)
        fn()
    end)
    return canvas:newImageData()
end

local function pixels(r, g, b)
    local data = love.image.newImageData(2, 2)
    data:mapPixel(function() return r, g, b, 1 end)
    return data
end

local shader_code = [[
extern vec4 shade;
vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {
    return shade * color;
}
]]

local function shaded()
    local shader = g.newShader(shader_code)
    shader:send("shade", {0, 1, 0, 1})
    return shader
end

local function check_shader_pixels(shader)
    local data = render(function()
        g.setShader(shader)
        fill()
        g.setShader()
    end)
    sample(data, 8, 8, 0, 1, 0, 1)
end

test("extra-new-shader", "love.graphics.newShader", function()
    check_shader_pixels(shaded())
    assert(not pcall(g.newShader, "vec4 effect() { invalid; }"))
end)

test("extra-validate-shader", "love.graphics.validateShader", function()
    assert(g.validateShader(true, shader_code))
    local ok, errors = g.validateShader(true, "vec4 effect() { invalid; }")
    assert(ok == false and type(errors) == "string" and #errors > 0)
end)

test("extra-get-shader", "love.graphics.getShader", function()
    assert(g.getShader() == nil)
    local shader = shaded()
    g.setShader(shader)
    g.push("all")
    g.setShader()
    assert(g.getShader() == nil)
    g.pop()
    assert(g.getShader() == shader)
end)

test("extra-set-shader", "love.graphics.setShader", function()
    local shader = shaded()
    local data = render(function()
        g.setShader(shader)
        g.rectangle("fill", 0, 0, 12, 24)
        g.setShader()
        g.rectangle("fill", 12, 0, 12, 24)
    end)
    sample(data, 4, 8, 0, 1, 0, 1)
    sample(data, 18, 8, 1, 1, 1, 1)
end)

test("extra-shader-warnings", "Shader:getWarnings", function()
    local shader = shaded()
    assert(type(shader:getWarnings()) == "string")
    check_shader_pixels(shader)
end)

test("extra-shader-uniform", "Shader:hasUniform", function()
    local shader = shaded()
    assert(shader:hasUniform("shade"))
    assert(not shader:hasUniform("nonexistent"))
    assert(not pcall(shader.send, shader, "nonexistent", 1))
end)

test("extra-shader-send", "Shader:send", function()
    local shader = g.newShader([[
        extern vec2 factors;
        extern float weights[2];
        extern mat2 channels;
        extern Image other;
        vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {
            vec2 c = channels * factors;
            return Texel(other, vec2(0.5)) * vec4(c, weights[0], weights[1]);
        }
    ]])
    shader:send("factors", {0, 1})
    shader:send("weights", 0, 1)
    shader:send("channels", "row", {0, 1, 0, 0})
    shader:send("other", g.newImage(pixels(1, 1, 1)))
    local data = render(function() g.setShader(shader); fill(); g.setShader() end)
    sample(data, 8, 8, 1, 0, 0, 1)
end)

test("extra-shader-color", "Shader:sendColor", function()
    local shader = g.newShader(shader_code)
    shader:sendColor("shade", {0, 1, 0})
    check_shader_pixels(shader)
end)

local function line(join)
    return render(function()
        g.setLineWidth(10)
        g.setLineStyle("rough")
        g.setLineJoin(join)
        g.line(4, 14, 14, 14, 14, 4)
    end)
end

test("extra-line-set", "love.graphics.setLineJoin", function()
    assert(not pcall(g.setLineJoin, "round"))
    sample(line("miter"), 17, 17, 1, 1, 1, 1)
    sample(line("none"), 17, 17, 0, 0, 0, 0)
end)

test("extra-line-get", "love.graphics.getLineJoin", function()
    assert(g.getLineJoin() == "miter")
    g.push("all")
    g.setLineJoin("bevel")
    assert(g.getLineJoin() == "bevel")
    g.pop()
    assert(g.getLineJoin() == "miter")
end)

test("extra-line-miter", "LineJoin/miter", function()
    sample(line("miter"), 18, 18, 1, 1, 1, 1)
end)

test("extra-line-bevel", "LineJoin/bevel", function()
    local data = line("bevel")
    sample(data, 15, 15, 1, 1, 1, 1)
    sample(data, 18, 18, 0, 0, 0, 0)
end)

test("extra-line-none", "LineJoin/none", function()
    local data = line("none")
    sample(data, 15, 15, 0, 0, 0, 0)
    sample(data, 10, 14, 1, 1, 1, 1)
end)

test("extra-wireframe-query", "love.graphics.isWireframe", function()
    assert(not g.isWireframe())
    g.push("all")
    g.setWireframe(true)
    assert(g.isWireframe())
    g.pop()
    assert(not g.isWireframe())
end)

test("extra-wireframe-draw", "love.graphics.setWireframe", function()
    local data = render(function()
        g.setWireframe(true)
        g.rectangle("fill", 2.5, 2.5, 16, 16)
        g.setWireframe(false)
        g.rectangle("fill", 20, 2, 4, 16)
    end)
    sample(data, 8, 2, 1, 1, 1, 1)
    sample(data, 6, 11, 0, 0, 0, 0)
    sample(data, 22, 8, 1, 1, 1, 1)
end)

local function layered()
    return g.newArrayImage({pixels(1, 0, 0), pixels(0, 1, 0)})
end

test("extra-new-array", "love.graphics.newArrayImage", function()
    local image = layered()
    assert(image:getTextureType() == "array" and image:getLayerCount() == 2)
    image:replacePixels(pixels(0, 0, 1), 2)
    local data = render(function() g.drawLayer(image, 2) end)
    sample(data, 1, 1, 0, 0, 1, 1)
end)

test("extra-draw-layer", "love.graphics.drawLayer", function()
    local image = layered()
    local quad = g.newQuad(0, 0, 1, 1, 2, 2)
    local data = render(function()
        g.drawLayer(image, 1, 0, 0, 0, 4)
        g.drawLayer(image, 2, quad, 10, 0, 0, 4)
    end)
    sample(data, 3, 3, 1, 0, 0, 1)
    sample(data, 11, 2, 0, 1, 0, 1)
    sample(data, 15, 2, 0, 0, 0, 0)
    assert(not pcall(g.drawLayer, image, 3))
end)

local function sample_texture(image, kind, coord)
    local code = "extern " .. kind .. " other; void effect() { love_PixelColor = Texel(other, " .. coord .. "); }"
    local shader = g.newShader(code)
    shader:send("other", image)
    return render(function() g.setShader(shader); fill(); g.setShader() end)
end

local function cube_texture()
    local red, green = pixels(1, 0, 0), pixels(0, 1, 0)
    local image = g.newCubeImage({red, green, red, red, red, red})
    assert(image:getTextureType() == "cube")
    local data = sample_texture(image, "CubeImage", "vec3(-1.0, 0.0, 0.0)")
    sample(data, 8, 8, 0, 1, 0, 1)
end
test("extra-new-cube", "love.graphics.newCubeImage", cube_texture)
test("extra-type-cube", "TextureType/cube", function() cube_texture() end)

local function volume_texture()
    local image = g.newVolumeImage({pixels(1, 0, 0), pixels(0, 1, 0)})
    image:setFilter("nearest", "nearest")
    assert(image:getTextureType() == "volume" and image:getDepth() == 2)
    local data = sample_texture(image, "VolumeImage", "vec3(0.5, 0.5, 0.75)")
    sample(data, 8, 8, 0, 1, 0, 1)
end
test("extra-new-volume", "love.graphics.newVolumeImage", volume_texture)
test("extra-type-volume", "TextureType/volume", function() volume_texture() end)
test("extra-type-array", "TextureType/array", function()
    local image = layered()
    assert(image:getTextureType() == "array" and image:getLayerCount() == 2)
    sample(sample_texture(image, "ArrayImage", "vec3(0.5, 0.5, 1.0)"), 8, 8, 0, 1, 0, 1)
end)

test("extra-linear-image", "Image:isFormatLinear", function()
    local data = pixels(1, 0, 0)
    assert(g.newImage(data, {linear = true}):isFormatLinear())
    assert(not g.newImage(data, {linear = false}):isFormatLinear())
end)

local function triangle()
    return g.newMesh({{2, 2}, {10, 2}, {2, 10}}, "triangles")
end

local function green_vertices(count)
    local format = {{"VertexColor", "float", 4}}
    local vertices = {}
    for i = 1, count do vertices[i] = {0, 1, 0, 1} end
    return g.newMesh(format, vertices)
end

local function attached_mesh()
    local mesh = triangle()
    mesh:attachAttribute("VertexColor", green_vertices(3), "pervertex")
    return mesh
end

test("extra-mesh-attach", "Mesh:attachAttribute", function()
    local mesh = attached_mesh()
    sample(render(function() g.draw(mesh) end), 3, 3, 0, 1, 0, 1)
end)

test("extra-mesh-detach", "Mesh:detachAttribute", function()
    local mesh = attached_mesh()
    assert(mesh:detachAttribute("VertexColor"))
    assert(not mesh:detachAttribute("VertexColor"))
    sample(render(function() g.draw(mesh) end), 3, 3, 1, 1, 1, 1)
end)

test("extra-attribute-pervertex", "VertexAttributeStep/pervertex", function()
    local mesh = attached_mesh()
    assert(mesh:isAttributeEnabled("VertexColor"))
    local before = render(function() g.draw(mesh) end)
    mesh:setAttributeEnabled("VertexColor", false)
    local after = render(function() g.draw(mesh) end)
    sample(before, 3, 3, 0, 1, 0, 1)
    sample(after, 3, 3, 1, 1, 1, 1)
end)

local function instanced()
    local mesh = triangle()
    local source = g.newMesh({{"Offset", "float", 2}}, {{0, 0}, {10, 0}})
    mesh:attachAttribute("Offset", source, "perinstance")
    local shader = g.newShader([[
        attribute vec2 Offset;
        vec4 position(mat4 transform_projection, vec4 position) {
            return transform_projection * (position + vec4(Offset, 0.0, 0.0));
        }
    ]])
    local data = render(function()
        g.setShader(shader)
        g.drawInstanced(mesh, 2)
        g.setShader()
    end)
    sample(data, 3, 3, 1, 1, 1, 1)
    sample(data, 13, 3, 1, 1, 1, 1)
    sample(data, 22, 3, 0, 0, 0, 0)
end

test("extra-draw-instanced", "love.graphics.drawInstanced", instanced)
test("extra-attribute-perinstance", "VertexAttributeStep/perinstance", instanced)

local function index_format(kind, size)
    local mesh = g.newMesh({{2, 2}, {10, 2}, {2, 10}, {23, 23}}, "triangles")
    local zero = string.rep(string.char(0), size - 1)
    local bytes = string.char(0) .. zero .. string.char(1) .. zero .. string.char(2) .. zero
    local file = love.filesystem.newFileData(bytes, "indices.bin")
    mesh:setVertexMap(file, kind)
    local indices = mesh:getVertexMap()
    assert(#indices == 3 and indices[1] == 1 and indices[3] == 3)
    sample(render(function() g.draw(mesh) end), 3, 3, 1, 1, 1, 1)
end

test("extra-index-uint16", "IndexDataType/uint16", function() index_format("uint16", 2) end)
test("extra-index-uint32", "IndexDataType/uint32", function() index_format("uint32", 4) end)

test("extra-sprite-add-layer", "SpriteBatch:addLayer", function()
    local batch = g.newSpriteBatch(layered(), 1)
    assert(batch:addLayer(2, 0, 0, 0, 4) == 1)
    assert(batch:addLayer(1, 10, 0, 0, 4) == 2)
    local data = render(function() g.draw(batch) end)
    sample(data, 2, 2, 0, 1, 0, 1)
    sample(data, 12, 2, 1, 0, 0, 1)
end)

test("extra-sprite-set-layer", "SpriteBatch:setLayer", function()
    local batch = g.newSpriteBatch(layered(), 1)
    batch:addLayer(1, 0, 0, 0, 4)
    batch:setLayer(1, 2, 10, 0, 0, 4)
    local data = render(function() g.draw(batch) end)
    sample(data, 2, 2, 0, 0, 0, 0)
    sample(data, 12, 2, 0, 1, 0, 1)
end)

test("extra-sprite-attach", "SpriteBatch:attachAttribute", function()
    local batch = g.newSpriteBatch(g.newImage(pixels(1, 1, 1)), 1)
    batch:add(0, 0, 0, 4)
    local source = g.newMesh({{"Shade", "float", 4}}, {{0,1,0,1}, {0,1,0,1}, {0,1,0,1}, {0,1,0,1}})
    batch:attachAttribute("Shade", source)
    local shader = g.newShader([[
        varying vec4 color;
        #ifdef VERTEX
        attribute vec4 Shade;
        vec4 position(mat4 matrix, vec4 vertex_position) {
            color = Shade;
            return matrix * vertex_position;
        }
        #endif
        #ifdef PIXEL
        void effect() { love_PixelColor = color; }
        #endif
    ]])
    local data = render(function() g.setShader(shader); g.draw(batch); g.setShader() end)
    sample(data, 2, 2, 0, 1, 0, 1)
end)

local function mipmaps(mode)
    local canvas = g.newCanvas(8, 8, {mipmaps = mode})
    assert(canvas:getMipmapMode() == mode and canvas:getMipmapCount() == 4)
    canvas:renderTo(function() g.clear(0, 1, 0, 1) end)
    if mode == "manual" then canvas:generateMipmaps() end
    local data = canvas:newImageData(1, 3)
    local width, height = data:getDimensions()
    assert(width == 2 and height == 2)
    sample(data, 1, 1, 0, 1, 0, 1)
end

test("extra-mipmap-auto", "MipmapMode/auto", function() mipmaps("auto") end)
test("extra-mipmap-manual", "MipmapMode/manual", function() mipmaps("manual") end)
test("extra-generate-mipmaps", "Canvas:generateMipmaps", function() mipmaps("manual") end)

local function texture_mipmap_filter()
    local data = love.image.newImageData(8, 8)
    data:mapPixel(function() return 0, 1, 0, 1 end)
    local texture = g.newImage(data, {mipmaps = true})
    texture:replacePixels(pixels(1, 0, 0), 1, 3, 0, 0, false)
    local shader = g.newShader([[
        extern Image source_image;
        void effect() { love_PixelColor = textureLod(source_image, vec2(0.5), 2.0); }
    ]])
    shader:send("source_image", texture)
    local function draw()
        return render(function() g.setShader(shader); fill(); g.setShader() end)
    end
    texture:setMipmapFilter("nearest", 0)
    local filter, sharpness = texture:getMipmapFilter()
    assert(filter == "nearest" and sharpness == 0)
    sample(draw(), 4, 4, 1, 0, 0, 1)
    texture:setMipmapFilter()
    filter, sharpness = texture:getMipmapFilter()
    assert(filter == nil and sharpness == 0)
    sample(draw(), 4, 4, 0, 1, 0, 1)
end

test("extra-get-mipmap-filter", "Texture:getMipmapFilter", function() texture_mipmap_filter() end)
test("extra-set-mipmap-filter", "Texture:setMipmapFilter", function() texture_mipmap_filter() end)

local function depth_sample_mode()
    local depth = g.newCanvas(8, 8, {format = "depth16", readable = true})
    local color = g.newCanvas(8, 8)
    g.setCanvas({color, depthstencil = depth})
    g.clear(0, 0, 0, 1, 0, 0.25)
    g.setCanvas()
    assert(depth:getDepthSampleMode() == nil)
    depth:setDepthSampleMode("less")
    assert(depth:getDepthSampleMode() == "less")
    local shader = g.newShader([[
        extern DepthImage depth;
        void effect() { love_PixelColor = vec4(texture(depth, vec3(0.5, 0.5, 0.5)), 0, 0, 1); }
    ]])
    shader:send("depth", depth)
    local function draw()
        return render(function() g.setShader(shader); fill(); g.setShader() end)
    end
    sample(draw(), 4, 4, 1, 0, 0, 1)
    depth:setDepthSampleMode("greater")
    sample(draw(), 4, 4, 0, 0, 0, 1)
    depth:setDepthSampleMode()
    assert(depth:getDepthSampleMode() == nil)
    assert(not pcall(color.setDepthSampleMode, color, "less"))
end

test("extra-get-depth-sample", "Texture:getDepthSampleMode", function() depth_sample_mode() end)
test("extra-set-depth-sample", "Texture:setDepthSampleMode", function() depth_sample_mode() end)

test("extra-screenshot", "love.graphics.captureScreenshot", function()
    local image
    g.clear(1, 0, 0, 1)
    g.setColor(0, 1, 0, 1)
    g.rectangle("fill", 0, 0, g.getWidth(), g.getHeight() / 2)
    g.captureScreenshot(function(result) image = result end)
    assert(image == nil)
    g.present()
    local w, h = image:getDimensions()
    local sw, sh = g.getPixelDimensions()
    assert(w == sw and h == sh)
    sample(image, 4, 4, 0, 1, 0, 1)
    sample(image, 4, h - 5, 1, 0, 0, 1)
end)

test("extra-screenshot-queue", "love.graphics.captureScreenshot", function()
    local order = ""
    g.captureScreenshot(function()
        order = order .. "a"
        g.captureScreenshot(function() order = order .. "c" end)
        collectgarbage()
    end)
    g.captureScreenshot(function() order = order .. "b" end)
    g.present()
    assert(order == "ab", order)
    g.present()
    assert(order == "abc", order)
end)

test("extra-discard", "love.graphics.discard", function()
    local first, second = g.newCanvas(12, 12), g.newCanvas(12, 12)
    first:renderTo(function() g.clear(0, 1, 0, 1) end)
    second:renderTo(function()
        g.clear(1, 0, 0, 1)
        g.discard(true, true)
        g.clear(0, 0, 1, 1)
    end)
    sample(first:newImageData(), 3, 3, 0, 1, 0, 1)
    sample(second:newImageData(), 3, 3, 0, 0, 1, 1)
end)

test("extra-stats", "love.graphics.getStats", function()
    local before = g.getStats()
    local image = layered()
    local canvas = g.newCanvas(24, 24)
    canvas:renderTo(function() g.drawLayer(image, 1); g.flushBatch() end)
    local reused = {marker = 9}
    assert(g.getStats(reused) == reused and reused.marker == 9)
    assert(reused.drawcalls > before.drawcalls and reused.canvasswitches > before.canvasswitches)
    assert(reused.texturememory >= 24 * 24 * 4 and reused.canvases >= 1)
end)

test("extra-texture-types", "love.graphics.getTextureTypes", function()
    local types = g.getTextureTypes()
    assert(types["2d"] and types.array and types.cube and types.volume)
    assert(types[layered():getTextureType()])
end)

test("extra-gamma", "love.graphics.isGammaCorrect", function()
    assert(g.isGammaCorrect() == false)
    local data = render(function() g.setColor(0.5, 0.5, 0.5, 1); fill() end)
    sample(data, 5, 5, 0.5, 0.5, 0.5, 1)
end)

local function color_format(name, expected)
    local formats = g.getCanvasFormats(true)
    local ok, canvas = pcall(g.newCanvas, 8, 8, {format = name, readable = true})
    assert(type(formats[name]) == "boolean" and ok == formats[name], tostring(canvas))
    if ok then
        assert(canvas:getFormat() == (expected or name))
        canvas:setFilter("nearest", "nearest")
        canvas:renderTo(function() g.clear(1, 0, 0, 1) end)
        sample(render(function() g.draw(canvas) end), 3, 3, 1, 0, 0, 1)
    end
end

local function depth_format(name)
    local formats = g.getCanvasFormats(false)
    local ok, canvas = pcall(g.newCanvas, 8, 8, {format = name, readable = false})
    assert(type(formats[name]) == "boolean" and ok == formats[name], tostring(canvas))
    if ok then
        assert(canvas:getFormat() == name and not canvas:isReadable())
        assert(not pcall(canvas.newImageData, canvas))
        local color = g.newCanvas(8, 8)
        g.setCanvas({color, depthstencil = canvas})
        g.clear(0, 1, 0, 1)
        g.setCanvas()
        sample(color:newImageData(), 3, 3, 0, 1, 0, 1)
    end
end

test("extra-canvas-formats", "love.graphics.getCanvasFormats", function()
    color_format("rgba8")
    depth_format("depth16")
end)
test("extra-format-r8", "PixelFormat/r8", function() color_format("r8") end)
test("extra-format-rg8", "PixelFormat/rg8", function() color_format("rg8") end)
test("extra-format-r16", "PixelFormat/r16", function() color_format("r16") end)
test("extra-format-rg16", "PixelFormat/rg16", function() color_format("rg16") end)
test("extra-format-rgba16", "PixelFormat/rgba16", function() color_format("rgba16") end)
test("extra-format-r16f", "PixelFormat/r16f", function() color_format("r16f") end)
test("extra-format-rg16f", "PixelFormat/rg16f", function() color_format("rg16f") end)
test("extra-format-rgba16f", "PixelFormat/rgba16f", function() color_format("rgba16f") end)
test("extra-format-r32f", "PixelFormat/r32f", function() color_format("r32f") end)
test("extra-format-rg32f", "PixelFormat/rg32f", function() color_format("rg32f") end)
test("extra-format-rgba32f", "PixelFormat/rgba32f", function() color_format("rgba32f") end)
test("extra-format-rgba4", "PixelFormat/rgba4", function() color_format("rgba4") end)
test("extra-format-rgb5a1", "PixelFormat/rgb5a1", function() color_format("rgb5a1") end)
test("extra-format-rgb565", "PixelFormat/rgb565", function() color_format("rgb565") end)
test("extra-format-rgb10a2", "PixelFormat/rgb10a2", function() color_format("rgb10a2") end)
test("extra-format-rg11b10f", "PixelFormat/rg11b10f", function() color_format("rg11b10f") end)
test("extra-format-srgba8", "PixelFormat/srgba8", function() color_format("srgba8") end)
test("extra-format-stencil8", "PixelFormat/stencil8", function() depth_format("stencil8") end)
test("extra-format-depth16", "PixelFormat/depth16", function() depth_format("depth16") end)
test("extra-format-depth24", "PixelFormat/depth24", function() depth_format("depth24") end)
test("extra-format-depth32f", "PixelFormat/depth32f", function() depth_format("depth32f") end)
test("extra-format-depth24stencil8", "PixelFormat/depth24stencil8", function() depth_format("depth24stencil8") end)
test("extra-format-depth32fstencil8", "PixelFormat/depth32fstencil8", function() depth_format("depth32fstencil8") end)
test("extra-format-normal", "PixelFormat/normal", function() color_format("normal", "rgba8") end)
test("extra-format-hdr", "PixelFormat/hdr", function() color_format("hdr", "rgba16f") end)
test("extra-format-unknown", "PixelFormat/unknown", function()
    assert(not g.getCanvasFormats().unknown)
    assert(not pcall(g.newCanvas, 4, 4, {format = "unknown"}))
end)

local function capability(name, fn)
    local supported = g.getSupported()
    assert(type(supported[name]) == "boolean")
    fn(supported[name])
end

local function clampzero(supported)
    local image = g.newImage(pixels(1, 0, 0))
    image:setFilter("nearest", "nearest")
    assert(image:setWrap("clampzero", "clampzero") == supported)
    local quad = g.newQuad(-2, -2, 6, 6, 2, 2)
    local data = render(function() g.draw(image, quad, 0, 0, 0, 3) end)
    sample(data, 7, 7, 1, 0, 0, 1)
    if supported then sample(data, 2, 2, 0, 0, 0, 0) end
end

test("extra-clampzero-wrap", "WrapMode/clampzero", function() capability("clampzero", clampzero) end)
test("extra-clampzero-feature", "GraphicsFeature/clampzero", function() capability("clampzero", clampzero) end)

test("extra-supported", "love.graphics.getSupported", function()
    local supported = g.getSupported()
    assert(supported.glsl3 and supported.instancing and supported.fullnpot)
    check_shader_pixels(shaded())
end)

test("extra-feature-fullnpot", "GraphicsFeature/fullnpot", function()
    capability("fullnpot", function(supported)
        assert(supported)
        local image = g.newImage(love.image.newImageData(3, 5), {mipmaps = true})
        assert(image:getMipmapCount() == 3 and image:setWrap("repeat", "repeat"))
    end)
end)

test("extra-feature-glsl3", "GraphicsFeature/glsl3", function()
    capability("glsl3", function(supported)
        assert(supported)
        local shader = g.newShader([[#pragma language glsl3
            void effect() { uint bits = 2u | 1u; love_PixelColor = vec4(float(bits == 3u), 0.0, 0.0, 1.0); }
        ]])
        sample(render(function() g.setShader(shader); fill(); g.setShader() end), 8, 8, 1, 0, 0, 1)
    end)
end)

test("extra-feature-instancing", "GraphicsFeature/instancing", function()
    capability("instancing", function(supported) assert(supported); instanced() end)
end)

test("extra-feature-lighten", "GraphicsFeature/lighten", function()
    capability("lighten", function(supported)
        assert(supported)
        local data = render(function()
            g.clear(0.7, 0.2, 0.3, 1)
            g.setBlendMode("lighten", "premultiplied")
            g.setColor(0.4, 0.8, 0.2, 1)
            fill()
        end)
        sample(data, 6, 6, 0.7, 0.8, 0.3, 1)
    end)
end)

test("extra-feature-highp", "GraphicsFeature/pixelshaderhighp", function()
    capability("pixelshaderhighp", function(supported)
        assert(supported)
        local shader = g.newShader([[
            extern float scale;
            void effect() { love_PixelColor = vec4(scale * 0.0000152587890625, 0.0, 0.0, 1.0); }
        ]])
        shader:send("scale", 65536)
        sample(render(function() g.setShader(shader); fill(); g.setShader() end), 8, 8, 1, 0, 0, 1)
    end)
end)

test("extra-feature-derivatives", "GraphicsFeature/shaderderivatives", function()
    capability("shaderderivatives", function(supported)
        assert(supported)
        local shader = g.newShader("void effect() { love_PixelColor = vec4(dFdx(gl_FragCoord.x), 0.0, 0.0, 1.0); }")
        sample(render(function() g.setShader(shader); fill(); g.setShader() end), 8, 8, 1, 0, 0, 1)
    end)
end)

test("extra-feature-multiformats", "GraphicsFeature/multicanvasformats", function()
    capability("multicanvasformats", function(supported)
        assert(supported)
        local first = g.newCanvas(12, 12, {format = "rgba8"})
        local second = g.newCanvas(12, 12, {format = "r8"})
        local shader = g.newShader("void effect() { love_Canvases[0] = vec4(0,1,0,1); love_Canvases[1] = vec4(1,0,0,1); }")
        g.setCanvas({first, second})
        g.setShader(shader)
        fill()
        g.setShader()
        g.setCanvas()
        sample(first:newImageData(), 4, 4, 0, 1, 0, 1)
        sample(render(function() g.draw(second) end), 4, 4, 1, 0, 0, 1)
    end)
end)

local function legacy_blend(mode, r, a, expected)
    local data = render(function()
        g.clear(0.5, 0, 0, 1)
        g.setColor(r, 0, 0, a)
        g.setBlendMode(mode)
        fill()
    end)
    sample(data, 6, 6, expected, 0, 0, 1, 2.1 / 255)
end

test("extra-blend-additive", "BlendMode/additive", function() legacy_blend("additive", 0.25, 1, 0.75) end)
test("extra-blend-subtractive", "BlendMode/subtractive", function() legacy_blend("subtractive", 0.25, 1, 0.25) end)
test("extra-blend-multiplicative", "BlendMode/multiplicative", function() legacy_blend("multiplicative", 0.5, 1, 0.25) end)
test("extra-blend-premultiplied", "BlendMode/premultiplied", function() legacy_blend("premultiplied", 0.25, 0.5, 0.5) end)
