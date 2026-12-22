from ziran.love.love import event, filesystem, graphics, math, open, run, window

love = open()
state = {"frames": 0}


def keypressed(key, scancode, isrepeat):
    print("key", key, str(isrepeat).lower())


def update(dt):
    state["frames"] += 1
    if state["frames"] == 2:
        window.setTitle("Game")
        print("title", window.getTitle())
        filesystem.setIdentity("ziran-love-languages")
        filesystem.write("note.txt", "saved")
        print("file", filesystem.read("note.txt")[0])
        math.setRandomSeed(7)
        roll = math.random(6)
        print("random", str(1 <= roll <= 6).lower())
        event.push("keypressed", "b", "b", False)
    if state["frames"] == 5:
        event.quit()


def draw():
    if state["frames"] != 2:
        return
    canvas = graphics.newCanvas(32, 32)
    graphics.setCanvas(canvas)
    graphics.setColor(1, 0, 0)
    graphics.polygon("fill", [0, 0, 32, 0, 32, 32, 0, 32])
    graphics.setColor(0, 0, 1)
    graphics.ellipse("fill", 16, 16, 8, 8)
    graphics.setCanvas()
    pixels = canvas.newImageData()
    corner = pixels.getPixel(2, 2)
    print("corner", corner[0], corner[2])
    middle = pixels.getPixel(16, 16)
    print("middle", middle[0], middle[2])


love.keypressed = keypressed
love.update = update
love.draw = draw
run()
