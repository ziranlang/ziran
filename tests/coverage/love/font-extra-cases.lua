local function test(id, feature, fn)
    local ok, detail = pcall(fn)
    detail = ok and "" or tostring(detail):gsub("[\r\n\t]", " ")
    print("LOVE_CASE\t" .. id .. "\t" .. feature .. "\t" .. (ok and "pass" or "fail") .. "\t" .. detail)
end

local g = love.graphics
local function near(a, b)
    assert(math.abs(a-b) < 0.00001, tostring(a) .. " != " .. tostring(b))
end
local function points(expected, ...)
    assert(#expected == select("#", ...))
    for i, x in ipairs(expected) do near(x, select(i, ...)) end
end
local function strip()
    local d = love.image.newImageData(9, 4)
    for y=0,3 do
        for x=1,2 do d:setPixel(x,y,1,0,0,1) end
        for x=4,7 do d:setPixel(x,y,0,1,0,1) end
    end
    return d
end
local function painted(font, text, justify)
    local canvas = g.newCanvas(24, 12)
    g.push("all")
    canvas:renderTo(function()
        g.clear(0,0,0,0)
        g.origin()
        g.setColor(1,1,1,1)
        if justify then g.printf(text, font, 0, 0, 14, "justify")
        else g.print(text, font, 0, 0) end
    end)
    g.pop()
    return canvas:newImageData()
end
test("api-love-graphics-newimagefont", "love.graphics.newImageFont", function()
    local font = g.newImageFont(strip(), "AB", 1)
    assert(font:getWidth("AB") == 8 and font:getHeight() == 4)
    local pixels = painted(font,"AB")
    points({1,0,0,1},pixels:getPixel(0,0))
    points({0,1,0,1},pixels:getPixel(3,0))
    assert(not pcall(g.newImageFont,strip(),"ABC"))
end)
test("api-love-font-newimagerasterizer", "love.font.newImageRasterizer", function()
    local f = love.font.newImageRasterizer(strip(),"Aé",2)
    assert(f:getGlyphCount() == 2 and f:hasGlyphs("Aé"))
    local glyph = f:getGlyphData("é")
    points({4,4},glyph:getDimensions())
    assert(glyph:getAdvance() == 6 and glyph:getFormat() == "rgba8")
    assert(glyph:getString() == string.rep(string.char(0,255,0,255),16))
end)
test("api-love-font-newbmfontrasterizer", "love.font.newBMFontRasterizer", function()
    local descriptor = "common lineHeight=12 base=8 pages=1\npage id=0 file=\"atlas.png\"\nchars count=1\nchar id=67 x=4 y=1 width=3 height=2 xoffset=2 yoffset=3 xadvance=6 page=0\n"
    local file = love.filesystem.newFileData(descriptor,"atlas.fnt")
    local f = love.font.newBMFontRasterizer(file, {strip()})
    assert(f:getHeight()==12 and f:getAscent()==8 and f:getGlyphCount()==1)
    local c = f:getGlyphData("C")
    points({2,5}, c:getBearing())
    assert(c:getAdvance()==6 and c:getSize()==24)
    assert(c:getString() == string.rep(string.char(0,255,0,255),6))
end)
test("api-font-setfallbacks", "Font:setFallbacks", function()
    local a = g.newImageFont(strip(),"AB")
    local b = g.newImageFont(strip(),"CD")
    assert(not a:hasGlyphs("D") and a:getWidth("D")==0)
    a:setFallbacks(b)
    assert(a:hasGlyphs("AD") and a:getWidth("AD")==6)
    points({0,1,0,1}, painted(a,"AD"):getPixel(3,0))
    a:setFallbacks()
    assert(not a:hasGlyphs("D") and a:getWidth("D")==0)
end)
test("api-alignmode-justify", "AlignMode/justify", function()
    local font = g.newImageFont(strip(),"A ")
    local pixels = painted(font,"A A AAAA",true)
    points({1,0,0,1},pixels:getPixel(12,0))
    points({0,0,0,0},pixels:getPixel(6,0))
    points({1,0,0,1},pixels:getPixel(0,4))
    points({0,0,0,0},pixels:getPixel(12,4))
end)
test("api-hintingmode-light", "HintingMode/light", function()
    local f = love.font.newTrueTypeRasterizer(17,"light")
    local glyph = f:getGlyphData("S")
    local bytes = glyph:getString()
    assert(glyph:getAdvance()>0 and #bytes>0)
    local ink, partial = false, false
    for i=2,#bytes,2 do
        local alpha = bytes:byte(i)
        ink = ink or alpha > 0
        partial = partial or (alpha > 0 and alpha < 255)
    end
    assert(ink and partial)
    assert(not pcall(love.font.newTrueTypeRasterizer,17,"unknown"))
end)
test("api-hintingmode-mono", "HintingMode/mono", function()
    local f = love.font.newTrueTypeRasterizer(17,"mono")
    local glyph = f:getGlyphData("S")
    local bytes = glyph:getString()
    assert(glyph:getAdvance()>0 and #bytes>0)
    local ink, partial = false, false
    for i=2,#bytes,2 do
        local alpha = bytes:byte(i)
        ink = ink or alpha > 0
        partial = partial or (alpha > 0 and alpha < 255)
    end
    assert(ink and not partial)
    assert(not pcall(love.font.newTrueTypeRasterizer,17,"unknown"))
end)
test("api-hintingmode-none", "HintingMode/none", function()
    local f = love.font.newTrueTypeRasterizer(17,"none")
    local glyph = f:getGlyphData("S")
    local bytes = glyph:getString()
    assert(glyph:getAdvance()>0 and #bytes>0)
    local ink, partial = false, false
    for i=2,#bytes,2 do
        local alpha = bytes:byte(i)
        ink = ink or alpha > 0
        partial = partial or (alpha > 0 and alpha < 255)
    end
    assert(ink and partial)
    assert(not pcall(love.font.newTrueTypeRasterizer,17,"unknown"))
end)
test("api-hintingmode-normal", "HintingMode/normal", function()
    local f = love.font.newTrueTypeRasterizer(17,"normal")
    local glyph = f:getGlyphData("S")
    local bytes = glyph:getString()
    assert(glyph:getAdvance()>0 and #bytes>0)
    local ink, partial = false, false
    for i=2,#bytes,2 do
        local alpha = bytes:byte(i)
        ink = ink or alpha > 0
        partial = partial or (alpha > 0 and alpha < 255)
    end
    assert(ink and partial)
    assert(not pcall(love.font.newTrueTypeRasterizer,17,"unknown"))
end)
