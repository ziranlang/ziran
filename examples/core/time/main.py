from datetime import date, timedelta

day = date(2024, 2, 28)
print((day + timedelta(days=1)).strftime("%Y%m%d"))
print((day + timedelta(days=2)).strftime("%Y%m%d"))
