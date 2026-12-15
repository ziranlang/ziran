"""Normalize text records, split fields and aggregate by name."""


def summarize(lines):
    totals = {}
    for line in lines:
        fields = line.strip().lower().split()
        name = fields[0]
        totals[name] = totals.get(name, 0) + int(fields[1])
    return totals


records = ['  WEST 12', 'east  25 ', ' West 3 ', ' EAST  6'] * 2500
result = summarize(records)
print(len(result), result['west'], result['east'])
