# Covers: Call
seen = []


def receive(**options):
    seen.append('called')
    return list(options.items())


def late():
    seen.append('late')
    return 5


left = {'filter': 'first'}
right = {'filter': 'last'}
for call in (
    lambda: receive(**{}),
    lambda: receive(**left, other=3, **{'z': 7}),
    lambda: receive(**left, **right),
    lambda: receive(filter='first', **right),
    lambda: receive(**left, filter='last'),
    lambda: receive(**left, **right, value=late()),
    lambda: receive(**{1: 2}),
    lambda: receive(**[('key', 'value')]),
):
    seen.clear()
    try:
        print(call(), seen)
    except TypeError as exc:
        print(type(exc).__name__, 'multiple values' in str(exc), 'filter' in str(exc), seen)
print(left, right, {**left, **right})
