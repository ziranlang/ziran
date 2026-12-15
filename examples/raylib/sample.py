from api import Raylib

def sample(step):
    return Raylib.ColorLerpRGBA(0x153967ff, 0x64efbaff, step / 8.0)
