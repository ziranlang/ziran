import numpy as np
import operator

for value in [np.array(7), np.array([]), np.array([[2, 4, 6], [1, 0, 3]], dtype='int32')]:
    for name in ['itemset', 'newbyteorder', 'ptp']:
        read = operator.attrgetter(name)
        for repeat in [0, 1]:
            try:
                read(value)
            except AttributeError as error:
                print(type(error).__name__)
                print(str(error))
            print(value.tolist())

value = np.linalg.inv(np.array([[2., 0.], [0., 4.]]))
for name in ['itemset', 'newbyteorder', 'ptp']:
    read = operator.attrgetter(name)
    for repeat in [0, 1]:
        try:
            read(value)
        except AttributeError as error:
            print(type(error).__name__)
            print(str(error))
print(int(np.ptp(np.array([[2, 4, 6], [1, 0, 3]]))))
