class Named:
    def __init__(self, name):
        self.name = name


def make():
    return Named("py")


def look(record, shape, items):
    return " ".join([str(value) for value in (
        record["unit"], record["count"], "unit" in record, "nothing" in record,
        shape.sides, shape.describe(), sum(items), len(items), items[-1])])
