"""Count a stream of repeated string keys in a growing dictionary."""


def frequencies(words):
    counts = {}
    for word in words:
        counts[word] = counts.get(word, 0) + 1
    return counts


words = ['red', 'green', 'blue', 'red', 'orange', 'blue'] * 20000
counts = frequencies(words)
print(len(counts), counts['red'], counts['green'], counts['blue'], counts['orange'])
