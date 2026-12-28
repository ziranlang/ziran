for order in ['little', 'big', 'invalid', 7]:
    try:
        print(int.from_bytes(b'\x80\xff', order, signed=True), int.from_bytes(b'\x80\xff', order))
    except (TypeError, ValueError) as exc:
        print(type(exc).__name__, str(exc))
