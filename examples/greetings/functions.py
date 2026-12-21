def twice(value):
    return value * 2


def greet(name):
    return "Hello, " + name + "!"


def describe(name, value):
    return greet(name) + " " + str(twice(value))
