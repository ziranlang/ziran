"""Drive a synchronous generator through normal sends, recovery and cleanup."""


def counter(cleanup):
    total = 0
    try:
        while True:
            try:
                delta = yield total
            except KeyError:
                delta = -1
            total += delta
    finally:
        cleanup.append(total)


def main(rounds):
    cleanup = []
    gen = counter(cleanup)
    checksum = gen.send(None)
    for i in range(rounds):
        if i % 32 == 31:
            checksum += gen.throw(KeyError(i))
        else:
            checksum += gen.send(i % 7)
    gen.close()
    print(checksum, cleanup)


main(int(input()))
