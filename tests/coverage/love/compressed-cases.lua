-- KTX 1.1, single-face 2D images. Build binary fixtures in memory so both
-- hosts see identical header fields, block payloads and mip boundaries.
local fs, image, g = love.filesystem, love.image, love.graphics
local function test(id, feature, fn)
    local ok, detail = pcall(fn)
    detail = ok and "" or tostring(detail):gsub("[\r\n\t]", " ")
    print("LOVE_CASE\t" .. id .. "\t" .. feature .. "\t" .. (ok and "pass" or "fail") .. "\t" .. detail)
end

local function word(n, big)
    local bytes = string.char(n % 256, math.floor(n / 256) % 256,
        math.floor(n / 65536) % 256, math.floor(n / 16777216) % 256)
    if big then return bytes:reverse() end
    return bytes
end

local magic = string.char(171) .. "KTX 11" .. string.char(187, 13, 10, 26, 10)
local function ktx(format, base, width, height, blocks, big, metadata)
    metadata = metadata or ""
    local bytes = magic
    for _, field in ipairs({0x04030201, 0, 1, 0, format, base, width, height, 0, 0, 1, #blocks, #metadata}) do
        bytes = bytes .. word(field, big)
    end
    bytes = bytes .. metadata
    for _, level in ipairs(blocks) do
        bytes = bytes .. word(#level, big) .. level
    end
    return bytes
end

local function file(bytes)
    return fs.newFileData(bytes, "texture.ktx")
end

-- BC1 red, green and blue endpoint blocks with all selectors equal to zero.
local red = string.char(0, 248) .. string.rep("\0", 6)
local green = string.char(224, 7) .. string.rep("\0", 6)
local blue = string.char(31, 0) .. string.rep("\0", 6)
local chain = {red .. green, blue, green, red}
local function mipmaps(big)
    return ktx(0x83f0, 0x1907, 8, 4, chain, big, word(4, big) .. "x\0y\0")
end
local function texture()
    return image.newCompressedData(file(mipmaps(false)))
end

test("ktx-probe", "love.image.isCompressed", function()
    assert(image.isCompressed(file(mipmaps(false))))
    assert(image.isCompressed(file(mipmaps(true))))
    assert(not image.isCompressed(file(magic .. "short")))
    assert(not image.isCompressed(file(magic .. string.rep("\0", 80))))
    assert(not image.isCompressed(file("not a KTX file")))
end)
test("ktx-file-and-data", "love.image.newCompressedData", function()
    local path = "coverage-texture.ktx"
    assert(fs.write(path, mipmaps(true)))
    assert(image.isCompressed(path))
    local data = image.newCompressedData(path)
    assert(fs.remove(path))
    assert(data:type() == "CompressedImageData" and data:typeOf("Data") and data:typeOf("Object"))
    assert(not data:typeOf("ImageData") and data:getSize() == 40)
    assert(data:getString() == table.concat(chain))
    local copy = data:clone()
    assert(copy ~= data and copy:getMipmapCount() == 4 and copy:getString() == data:getString())
    assert(not pcall(image.newCompressedData, path))
end)
test("ktx-invalid-lengths", "love.image.newCompressedData", function()
    local valid = mipmaps(false)
    for _, length in ipairs({0, 12, 63, 64, 70, 73, 76, 90, #valid - 1}) do
        assert(not pcall(image.newCompressedData, file(valid:sub(1, length))))
    end
    for _, offset in ipairs({16, 20, 24, 28, 36, 40, 44, 48, 52, 56, 60, 72}) do
        local broken = valid:sub(1, offset) .. word(0xffffffff) .. valid:sub(offset + 5)
        assert(not pcall(image.newCompressedData, file(broken)), tostring(offset))
    end
    assert(not pcall(image.newCompressedData, file(ktx(0x83f0, 0x1907, 8, 8, {red}))))
    assert(not pcall(image.newCompressedData, file(ktx(0x83f0, 0x1907, 1, 1, {red, blue}))))
end)
test("ktx-level-width", "CompressedImageData:getWidth", function()
    local t = texture()
    assert(t:getWidth() == 8 and t:getWidth(2) == 4 and t:getWidth(4) == 1)
    assert(not pcall(t.getWidth, t, 0))
end)
test("ktx-level-height", "CompressedImageData:getHeight", function()
    local t = texture()
    assert(t:getHeight() == 4 and t:getHeight(3) == 1 and t:getHeight(4) == 1)
    assert(not pcall(t.getHeight, t, 5))
end)
test("ktx-level-size", "CompressedImageData:getDimensions", function()
    local t = texture()
    local w, h = t:getDimensions(3)
    assert(w == 2 and h == 1 and not pcall(t.getDimensions, t, -1))
end)
test("ktx-level-count", "CompressedImageData:getMipmapCount", function()
    assert(texture():getMipmapCount() == 4)
    local single = ktx(0x83f0, 0x1907, 4, 4, {blue})
    local implicit = single:sub(1, 56) .. word(0) .. single:sub(61)
    assert(image.newCompressedData(file(implicit)):getMipmapCount() == 1)
end)
test("ktx-srgb", "CompressedImageData:getFormat", function()
    local srgb = ktx(0x8c4c, 0x1907, 4, 4, {green})
    assert(image.newCompressedData(file(srgb)):getFormat() == "DXT1")
    assert(texture():getFormat() == "DXT1")
end)
test("image-format-table", "love.graphics.getImageFormats", function()
    local t = {preserved = true, rgba8 = false}
    assert(g.getImageFormats(t) == t and t.preserved and t.rgba8)
    assert(t.DXT1 and t.depth16 == nil and t.invalid == nil)
    assert(g.getImageFormats() ~= t)
end)
test("ktx-draw", "Image:isCompressed", function()
    g.reset()
    local t = g.newImage(texture())
    assert(t:isCompressed() and not g.newImage(image.newImageData(2, 2)):isCompressed())
    assert(t:getMipmapCount() == 4 and t:getWidth(2) == 4 and t:getHeight(4) == 1)
    local w, h = t:getPixelDimensions(3)
    assert(w == 2 and h == 1 and not pcall(t.getDimensions, t, 5))
    assert(not pcall(t.replacePixels, t, image.newImageData(8, 4)))
    t:setFilter("nearest", "nearest")
    local canvas = g.newCanvas(8, 4)
    canvas:renderTo(function() g.draw(t) end)
    local pixels = canvas:newImageData()
    local r, g1, b, a = pixels:getPixel(1, 1)
    assert(r == 1 and g1 == 0 and b == 0 and a == 1)
    r, g1, b, a = pixels:getPixel(6, 1)
    assert(r == 0 and g1 == 1 and b == 0 and a == 1)
end)

-- Sizes below refer to a 16x16 image. Include partial blocks for ASTC and
-- separately check that every advertised PixelFormat accepts a real upload.
local function checkBlocks(name, code, base, size)
    return function()
        local bytes = string.rep("\0", size)
        local data = image.newCompressedData(file(ktx(code, base, 16, 16, {bytes}, true)))
        assert(data:getFormat() == name and data:getSize() == size and data:getString() == bytes)
        assert(not pcall(image.newCompressedData, file(ktx(code, base, 16, 16, {bytes:sub(5)}))))
    end
end
local function checkUpload(name, code, base, size)
    return function()
        local advertised = g.getImageFormats()[name]
        assert(type(advertised) == "boolean")
        local src = file(ktx(code, base, 16, 16, {string.rep("\0", size)}))
        assert(image.newCompressedData(src):getFormat() == name)
        local ok, t = pcall(g.newImage, src)
        assert(ok == advertised, tostring(t))
        if ok then
            assert(t:getFormat() == name and t:isCompressed() and t:getPixelWidth() == 16)
        else
            assert(tostring(t):find("Unsupported compressed texture", 1, true))
        end
    end
end
test("ktx-blocks-DXT1", "CompressedImageFormat/DXT1", checkBlocks("DXT1", 0x83f0, 0x1907, 128))
test("ktx-blocks-DXT3", "CompressedImageFormat/DXT3", checkBlocks("DXT3", 0x83f2, 0x1908, 256))
test("ktx-blocks-DXT5", "CompressedImageFormat/DXT5", checkBlocks("DXT5", 0x83f3, 0x1908, 256))
test("ktx-blocks-BC4", "CompressedImageFormat/BC4", checkBlocks("BC4", 0x8dbb, 0x1903, 128))
test("ktx-blocks-BC4s", "CompressedImageFormat/BC4s", checkBlocks("BC4s", 0x8dbc, 0x1903, 128))
test("ktx-blocks-BC5", "CompressedImageFormat/BC5", checkBlocks("BC5", 0x8dbd, 0x8227, 256))
test("ktx-blocks-BC5s", "CompressedImageFormat/BC5s", checkBlocks("BC5s", 0x8dbe, 0x8227, 256))
test("ktx-blocks-BC6h", "CompressedImageFormat/BC6h", checkBlocks("BC6h", 0x8e8f, 0x1907, 256))
test("ktx-blocks-BC6hs", "CompressedImageFormat/BC6hs", checkBlocks("BC6hs", 0x8e8e, 0x1907, 256))
test("ktx-blocks-BC7", "CompressedImageFormat/BC7", checkBlocks("BC7", 0x8e8c, 0x1908, 256))
test("ktx-blocks-PVR1rgb2", "CompressedImageFormat/PVR1rgb2", checkBlocks("PVR1rgb2", 0x8c01, 0x1907, 64))
test("ktx-blocks-PVR1rgb4", "CompressedImageFormat/PVR1rgb4", checkBlocks("PVR1rgb4", 0x8c00, 0x1907, 128))
test("ktx-blocks-PVR1rgba2", "CompressedImageFormat/PVR1rgba2", checkBlocks("PVR1rgba2", 0x8c03, 0x1908, 64))
test("ktx-blocks-PVR1rgba4", "CompressedImageFormat/PVR1rgba4", checkBlocks("PVR1rgba4", 0x8c02, 0x1908, 128))
test("ktx-blocks-ETC1", "CompressedImageFormat/ETC1", checkBlocks("ETC1", 0x8d64, 0x1907, 128))
test("ktx-blocks-ETC2rgb", "CompressedImageFormat/ETC2rgb", checkBlocks("ETC2rgb", 0x9274, 0x1907, 128))
test("ktx-blocks-ETC2rgba1", "CompressedImageFormat/ETC2rgba1", checkBlocks("ETC2rgba1", 0x9276, 0x1908, 128))
test("ktx-blocks-ETC2rgba", "CompressedImageFormat/ETC2rgba", checkBlocks("ETC2rgba", 0x9278, 0x1908, 256))
test("ktx-blocks-EACr", "CompressedImageFormat/EACr", checkBlocks("EACr", 0x9270, 0x1903, 128))
test("ktx-blocks-EACrs", "CompressedImageFormat/EACrs", checkBlocks("EACrs", 0x9271, 0x1903, 128))
test("ktx-blocks-EACrg", "CompressedImageFormat/EACrg", checkBlocks("EACrg", 0x9272, 0x8227, 256))
test("ktx-blocks-EACrgs", "CompressedImageFormat/EACrgs", checkBlocks("EACrgs", 0x9273, 0x8227, 256))
test("ktx-blocks-ASTC4x4", "CompressedImageFormat/ASTC4x4", checkBlocks("ASTC4x4", 0x93b0, 0x1908, 256))
test("ktx-blocks-ASTC5x4", "CompressedImageFormat/ASTC5x4", checkBlocks("ASTC5x4", 0x93b1, 0x1908, 256))
test("ktx-blocks-ASTC5x5", "CompressedImageFormat/ASTC5x5", checkBlocks("ASTC5x5", 0x93b2, 0x1908, 256))
test("ktx-blocks-ASTC6x5", "CompressedImageFormat/ASTC6x5", checkBlocks("ASTC6x5", 0x93b3, 0x1908, 192))
test("ktx-blocks-ASTC6x6", "CompressedImageFormat/ASTC6x6", checkBlocks("ASTC6x6", 0x93b4, 0x1908, 144))
test("ktx-blocks-ASTC8x5", "CompressedImageFormat/ASTC8x5", checkBlocks("ASTC8x5", 0x93b5, 0x1908, 128))
test("ktx-blocks-ASTC8x6", "CompressedImageFormat/ASTC8x6", checkBlocks("ASTC8x6", 0x93b6, 0x1908, 96))
test("ktx-blocks-ASTC8x8", "CompressedImageFormat/ASTC8x8", checkBlocks("ASTC8x8", 0x93b7, 0x1908, 64))
test("ktx-blocks-ASTC10x5", "CompressedImageFormat/ASTC10x5", checkBlocks("ASTC10x5", 0x93b8, 0x1908, 128))
test("ktx-blocks-ASTC10x6", "CompressedImageFormat/ASTC10x6", checkBlocks("ASTC10x6", 0x93b9, 0x1908, 96))
test("ktx-blocks-ASTC10x8", "CompressedImageFormat/ASTC10x8", checkBlocks("ASTC10x8", 0x93ba, 0x1908, 64))
test("ktx-blocks-ASTC10x10", "CompressedImageFormat/ASTC10x10", checkBlocks("ASTC10x10", 0x93bb, 0x1908, 64))
test("ktx-blocks-ASTC12x10", "CompressedImageFormat/ASTC12x10", checkBlocks("ASTC12x10", 0x93bc, 0x1908, 64))
test("ktx-blocks-ASTC12x12", "CompressedImageFormat/ASTC12x12", checkBlocks("ASTC12x12", 0x93bd, 0x1908, 64))
test("ktx-upload-DXT1", "PixelFormat/DXT1", checkUpload("DXT1", 0x83f0, 0x1907, 128))
test("ktx-upload-DXT3", "PixelFormat/DXT3", checkUpload("DXT3", 0x83f2, 0x1908, 256))
test("ktx-upload-DXT5", "PixelFormat/DXT5", checkUpload("DXT5", 0x83f3, 0x1908, 256))
test("ktx-upload-BC4", "PixelFormat/BC4", checkUpload("BC4", 0x8dbb, 0x1903, 128))
test("ktx-upload-BC4s", "PixelFormat/BC4s", checkUpload("BC4s", 0x8dbc, 0x1903, 128))
test("ktx-upload-BC5", "PixelFormat/BC5", checkUpload("BC5", 0x8dbd, 0x8227, 256))
test("ktx-upload-BC5s", "PixelFormat/BC5s", checkUpload("BC5s", 0x8dbe, 0x8227, 256))
test("ktx-upload-BC6h", "PixelFormat/BC6h", checkUpload("BC6h", 0x8e8f, 0x1907, 256))
test("ktx-upload-BC6hs", "PixelFormat/BC6hs", checkUpload("BC6hs", 0x8e8e, 0x1907, 256))
test("ktx-upload-BC7", "PixelFormat/BC7", checkUpload("BC7", 0x8e8c, 0x1908, 256))
test("ktx-upload-PVR1rgb2", "PixelFormat/PVR1rgb2", checkUpload("PVR1rgb2", 0x8c01, 0x1907, 64))
test("ktx-upload-PVR1rgb4", "PixelFormat/PVR1rgb4", checkUpload("PVR1rgb4", 0x8c00, 0x1907, 128))
test("ktx-upload-PVR1rgba2", "PixelFormat/PVR1rgba2", checkUpload("PVR1rgba2", 0x8c03, 0x1908, 64))
test("ktx-upload-PVR1rgba4", "PixelFormat/PVR1rgba4", checkUpload("PVR1rgba4", 0x8c02, 0x1908, 128))
test("ktx-upload-ETC1", "PixelFormat/ETC1", checkUpload("ETC1", 0x8d64, 0x1907, 128))
test("ktx-upload-ETC2rgb", "PixelFormat/ETC2rgb", checkUpload("ETC2rgb", 0x9274, 0x1907, 128))
test("ktx-upload-ETC2rgba1", "PixelFormat/ETC2rgba1", checkUpload("ETC2rgba1", 0x9276, 0x1908, 128))
test("ktx-upload-ETC2rgba", "PixelFormat/ETC2rgba", checkUpload("ETC2rgba", 0x9278, 0x1908, 256))
test("ktx-upload-EACr", "PixelFormat/EACr", checkUpload("EACr", 0x9270, 0x1903, 128))
test("ktx-upload-EACrs", "PixelFormat/EACrs", checkUpload("EACrs", 0x9271, 0x1903, 128))
test("ktx-upload-EACrg", "PixelFormat/EACrg", checkUpload("EACrg", 0x9272, 0x8227, 256))
test("ktx-upload-EACrgs", "PixelFormat/EACrgs", checkUpload("EACrgs", 0x9273, 0x8227, 256))
test("ktx-upload-ASTC4x4", "PixelFormat/ASTC4x4", checkUpload("ASTC4x4", 0x93b0, 0x1908, 256))
test("ktx-upload-ASTC5x4", "PixelFormat/ASTC5x4", checkUpload("ASTC5x4", 0x93b1, 0x1908, 256))
test("ktx-upload-ASTC5x5", "PixelFormat/ASTC5x5", checkUpload("ASTC5x5", 0x93b2, 0x1908, 256))
test("ktx-upload-ASTC6x5", "PixelFormat/ASTC6x5", checkUpload("ASTC6x5", 0x93b3, 0x1908, 192))
test("ktx-upload-ASTC6x6", "PixelFormat/ASTC6x6", checkUpload("ASTC6x6", 0x93b4, 0x1908, 144))
test("ktx-upload-ASTC8x5", "PixelFormat/ASTC8x5", checkUpload("ASTC8x5", 0x93b5, 0x1908, 128))
test("ktx-upload-ASTC8x6", "PixelFormat/ASTC8x6", checkUpload("ASTC8x6", 0x93b6, 0x1908, 96))
test("ktx-upload-ASTC8x8", "PixelFormat/ASTC8x8", checkUpload("ASTC8x8", 0x93b7, 0x1908, 64))
test("ktx-upload-ASTC10x5", "PixelFormat/ASTC10x5", checkUpload("ASTC10x5", 0x93b8, 0x1908, 128))
test("ktx-upload-ASTC10x6", "PixelFormat/ASTC10x6", checkUpload("ASTC10x6", 0x93b9, 0x1908, 96))
test("ktx-upload-ASTC10x8", "PixelFormat/ASTC10x8", checkUpload("ASTC10x8", 0x93ba, 0x1908, 64))
test("ktx-upload-ASTC10x10", "PixelFormat/ASTC10x10", checkUpload("ASTC10x10", 0x93bb, 0x1908, 64))
test("ktx-upload-ASTC12x10", "PixelFormat/ASTC12x10", checkUpload("ASTC12x10", 0x93bc, 0x1908, 64))
test("ktx-upload-ASTC12x12", "PixelFormat/ASTC12x12", checkUpload("ASTC12x12", 0x93bd, 0x1908, 64))
