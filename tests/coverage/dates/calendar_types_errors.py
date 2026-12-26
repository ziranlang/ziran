import calendar

month = calendar.IllegalMonthError(13)
print(month.month, month.args, str(month), repr(month))
weekday = calendar.IllegalWeekdayError(-1)
print(weekday.weekday, weekday.args, str(weekday), repr(weekday))
for error in [month, weekday]:
    print(error.add_note('first'), error.add_note('second'), error.__notes__)
    print(error.with_traceback(None) is error, error.__traceback__)
    try:
        error.add_note(0)
    except TypeError:
        print('invalid note')
    try:
        error.with_traceback(1)
    except TypeError:
        print('invalid traceback')
    try:
        raise error
    except ValueError as caught:
        print(caught is error, caught.args)

try:
    calendar.monthrange(2024, 14)
except calendar.IllegalMonthError as exc:
    print(exc.month, str(exc), exc.args)
try:
    calendar.setfirstweekday(8)
except calendar.IllegalWeekdayError as exc:
    print(exc.weekday, str(exc), exc.args)
print(issubclass(calendar.IllegalMonthError, IndexError))
