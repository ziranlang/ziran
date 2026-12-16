import numpy as np


def set_itemset(value):
    value.itemset = 9


def set_newbyteorder(value):
    value.newbyteorder = 9


def set_ptp(value):
    value.ptp = 9


def delete_itemset(value):
    del value.itemset


def delete_newbyteorder(value):
    del value.newbyteorder


def delete_ptp(value):
    del value.ptp


values = [np.array(7), np.array([]), np.array([[2, 4], [1, 0]], dtype='int32')]
values.append(np.linalg.inv(np.array([[2., 0.], [0., 4.]])))
for value in values:
    before = value.tolist()
    for name in ['itemset', 'newbyteorder', 'ptp']:
        for operation in ['set', 'delete']:
            for repeat in [0, 1]:
                try:
                    if operation == 'set':
                        setattr(value, name, 9)
                    else:
                        delattr(value, name)
                    print('unexpected mutation')
                except AttributeError as error:
                    print(type(error).__name__, str(error))
                print(getattr(value, name, 'removed'), value.tolist() == before)
    for operation in [set_itemset, set_newbyteorder, set_ptp,
                      delete_itemset, delete_newbyteorder, delete_ptp]:
        try:
            operation(value)
            print('unexpected mutation')
        except AttributeError as error:
            print(type(error).__name__, str(error))
        print(value.tolist() == before)
