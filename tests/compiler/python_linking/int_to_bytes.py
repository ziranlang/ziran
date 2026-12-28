for order in ['little', 'big', 'invalid', 7]:
    try:
        print((-123).to_bytes(3, order, signed=True))
    except (TypeError, ValueError) as exc:
        print(type(exc).__name__, str(exc))
