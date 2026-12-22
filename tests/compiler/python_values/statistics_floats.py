import statistics as s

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


show('s.mean([x,w])', lambda: s.mean([x,w]))
show('s.mean([1.0,3.0])', lambda: s.mean([1.0,3.0]))
show('s.median([x,w,3.5])', lambda: s.median([x,w,3.5]))
show('s.median([1.0,3.0])', lambda: s.median([1.0,3.0]))
show('s.mode([w,w,x])', lambda: s.mode([w,w,x]))
show('s.stdev([x,w])', lambda: s.stdev([x,w]))
show('s.pvariance([1.0,3.0])', lambda: s.pvariance([1.0,3.0]))
show('s.fmean([1.0,3.0])', lambda: s.fmean([1.0,3.0]))
show('s.fmean([x,w],[1.0,2.0])', lambda: s.fmean([x,w],[1.0,2.0]))
show('s.quantiles([1.0,2.0,3.0,4.0])', lambda: s.quantiles([1.0,2.0,3.0,4.0]))
show('s.geometric_mean([2.0,8.0])', lambda: s.geometric_mean([2.0,8.0]))
show('s.harmonic_mean([2.0,2.0])', lambda: s.harmonic_mean([2.0,2.0]))
show('s.linear_regression([1.0,2.0],[2.0,4.0])', lambda: s.linear_regression([1.0,2.0],[2.0,4.0]))
show('s.correlation([1.0,2.0,3.0],[1.0,2.0,3.0])', lambda: s.correlation([1.0,2.0,3.0],[1.0,2.0,3.0]))
show('s.median_low([1.0,3.0])', lambda: s.median_low([1.0,3.0]))
show('s.multimode([w,x,w])', lambda: s.multimode([w,x,w]))
show('s.NormalDist(w,x).cdf(w)', lambda: s.NormalDist(w,x).cdf(w))
show('s.NormalDist(1.0,2.0).mean', lambda: s.NormalDist(1.0,2.0).mean)
show('s.median_grouped([1.0,2.0,3.0],1.0)', lambda: s.median_grouped([1.0,2.0,3.0],1.0))
