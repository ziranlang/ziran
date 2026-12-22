def numbers():
    return [30, 10, 20]


def record():
    return {"zebra": 1, "apple": 2, "mid": 3}


def shown(items):
    return ",".join([str(item) for item in items]) + ":" + str(len(items))
