# Covers: stdlib.types.CoroutineType
# Reads: stdlib.types.CoroutineType.cr_frame stdlib.types.CoroutineType.cr_running stdlib.types.CoroutineType.cr_suspended stdlib.types.CoroutineType.cr_await
import asyncio
import sys
import types


def show(work):
    print(isinstance(work, types.CoroutineType), work.cr_running,
          work.cr_suspended, work.cr_await is None, work.cr_frame is None)


async def child():
    show(outer)
    show(inner)
    print(sys._getframe() is inner.cr_frame)
    await asyncio.sleep(0)
    show(outer)
    show(inner)
    return 21


async def parent():
    show(outer)
    print(sys._getframe() is outer.cr_frame)
    value = await inner
    show(outer)
    show(inner)
    return 2 * value


async def fail():
    await asyncio.sleep(0)
    raise ValueError('stopped')


async def pause():
    try:
        await asyncio.sleep(0)
    finally:
        print('resumed', sys._getframe() is first.cr_frame, sys._getframe() is second.cr_frame)


async def main():
    frame = outer.cr_frame
    show(outer)
    show(inner)
    print(frame.f_code is outer.cr_code, frame.f_lineno, frame.f_back)
    task = asyncio.create_task(outer)
    await asyncio.sleep(0)
    show(outer)
    show(inner)
    print(outer.cr_await is inner, outer.cr_frame is frame, frame.f_lineno)
    print(await task)
    show(outer)
    show(inner)
    failed = fail()
    try:
        await failed
    except ValueError as exc:
        print(str(exc))
        show(failed)
        show(main_work)
    left = asyncio.create_task(first)
    right = asyncio.create_task(second)
    await asyncio.sleep(0)
    print(first.cr_frame is second.cr_frame, first.cr_code is second.cr_code)
    show(first)
    show(second)
    print(left.cancel())
    try:
        await left
    except asyncio.CancelledError:
        show(first)
    await right
    show(second)
    for key in ('cr_frame', 'cr_running', 'cr_suspended', 'cr_await'):
        try:
            setattr(outer, key, False)
        except AttributeError as exc:
            print(str(exc))


outer, inner = parent(), child()
first, second = pause(), pause()
main_work = main()
asyncio.run(main_work)
show(main_work)
