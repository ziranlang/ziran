# Covers: Starred Tuple Assign Try
first, *middle, last = range(6)
print(first, middle, last)
try:
    left, right = [1]
except ValueError:
    print('too short')
