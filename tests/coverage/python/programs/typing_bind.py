# Covers: stdlib.typing
from typing import TypeVar, get_type_hints

T = 'outer'

class Store[T]:
    def set(self, item: T) -> T:
        return item

    def convert[U](self, item: U) -> tuple[T, U]:
        return (T, item)

store = Store[int]()
print(store.set(3), store.convert('alpha'), T)
print(Store.convert.__type_params__, store.convert.__type_params__)
print(get_type_hints(Store.convert), Store.__parameters__, Store.__type_params__)
