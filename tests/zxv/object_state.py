from object_state_module import forge, make, mark, readState


class Clock:
    def __init__(self):
        self.name = "wall"


made = make({"unit": "s"})
print(readState(made)["unit"], readState(5) is None)
clock = mark(Clock(), 3)
print(clock.name, readState(clock))
mark(clock, 4)
try:
    forge(clock)
    print("forged")
except Exception as error:
    print("refused:", error, readState(clock))
