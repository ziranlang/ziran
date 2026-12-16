import datetime

for i in range(16):
    day = datetime.date(1800 + i * 25, 3, 1)
    print(day.toordinal(), day.weekday())
