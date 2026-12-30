import math
from orbit import Love

angle = 0
speed = 1
graphics = Love.graphics


def load(*args):
    Love.window.setMode(720, 360)
    graphics.setBackgroundColor(0.05, 0.08, 0.18)


def reverse(*args):
    global speed
    speed = -speed


def update(dt):
    global angle
    angle += dt * speed


def draw():
    graphics.setColor(1, 0.75, 0.26)
    graphics.circle("fill", 360, 180, 32)
    for i in range(1, 4):
        radius = 30 + i * 40
        phase = angle * 2 / i + i * 2
        graphics.setColor(0.2, 0.31, 0.47)
        graphics.circle("line", 360, 180, radius)
        graphics.setColor(0.2 * i, 0.95, 1)
        graphics.circle("fill", 360 + radius * math.cos(phase),
                        180 + radius * math.sin(phase), 5 + i * 3)


game = Love.open()
game.load = load
game.mousepressed = reverse
game.update = update
game.draw = draw
Love.run()
