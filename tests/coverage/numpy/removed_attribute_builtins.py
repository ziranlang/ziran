import numpy as np

values = [np.array(7), np.array([]), np.array([[2, 4], [1, 0]], dtype='int32')]
values.append(np.linalg.inv(np.array([[2., 0.], [0., 4.]])))
for value in values:
    for name in ['itemset', 'newbyteorder', 'ptp']:
        print(hasattr(value, name))
        print(getattr(value, name, 'removed'))
        print(getattr(value, name, None))
