# Covers: stdlib.statistics.StatisticsError stdlib.statistics.StatisticsError.add_note stdlib.statistics.StatisticsError.args stdlib.statistics.StatisticsError.with_traceback
import statistics


def check(error, arguments, add_note, with_traceback):
    print(type(error).__name__, arguments.__get__(error))
    print(add_note(error, 'source'), add_note(error, 'context'), error.__notes__)
    try:
        raise error
    except BaseException as caught:
        print(caught is error, with_traceback(caught, None) is error, caught.__traceback__)


check(statistics.StatisticsError('failure'), statistics.StatisticsError.args,
      statistics.StatisticsError.add_note, statistics.StatisticsError.with_traceback)
