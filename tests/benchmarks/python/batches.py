"""Many small, independently bounded inner loops."""


def total(rows, width):
    result = 0
    for row in range(rows):
        for column in range(width):
            result += (column * 9 + row) % 13
    return result


print(total(30000, 10))
