import datetime as d

# Python passes its own float objects to these packages. Each case is compared with
# CPython; known.txt names those that still differ.
x = 1.5
w = 2.0


def show(name, value):
    try:
        text = repr(value())
    except Exception as error:
        text = type(error).__name__ + ": " + str(error)
    print(name, "=>", text)


show('d.timedelta(x)', lambda: d.timedelta(x))
show('d.timedelta(w)', lambda: d.timedelta(w))
show('d.timedelta(hours=x)', lambda: d.timedelta(hours=x))
show('d.timedelta(seconds=w)', lambda: d.timedelta(seconds=w))
show('d.timedelta(1)*x', lambda: d.timedelta(1)*x)
show('d.timedelta(1)*w', lambda: d.timedelta(1)*w)
show('x*d.timedelta(2)', lambda: x*d.timedelta(2))
show('d.timedelta(3)/w', lambda: d.timedelta(3)/w)
show('d.timedelta(3)/d.timedelta(1)', lambda: d.timedelta(3)/d.timedelta(1))
show('d.timedelta(3)//d.timedelta(1)', lambda: d.timedelta(3)//d.timedelta(1))
show('d.timedelta(seconds=x).total_seconds()', lambda: d.timedelta(seconds=x).total_seconds())
show('d.timedelta(seconds=2).total_seconds()', lambda: d.timedelta(seconds=2).total_seconds())
show('d.datetime.fromtimestamp(x,d.timezone.utc)', lambda: d.datetime.fromtimestamp(x,d.timezone.utc))
show('d.datetime.fromtimestamp(w,d.timezone.utc)', lambda: d.datetime.fromtimestamp(w,d.timezone.utc))
show('d.datetime(1970,1,1,0,0,2,tzinfo=d.timezone.utc).timestamp()', lambda: d.datetime(1970,1,1,0,0,2,tzinfo=d.timezone.utc).timestamp())
show('d.date(w,1,1)', lambda: d.date(w,1,1))
show('d.datetime(2020,1,1)+d.timedelta(x)', lambda: d.datetime(2020,1,1)+d.timedelta(x))
show('d.timedelta(milliseconds=x)', lambda: d.timedelta(milliseconds=x))
show('d.time(w)', lambda: d.time(w))
