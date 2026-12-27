# Covers: stdlib.queue.Empty.add_note stdlib.queue.Empty.with_traceback stdlib.queue.Empty.args
import queue

error = queue.Empty('waiting', 4)
print(queue.Empty.args.__get__(error))
print(queue.Empty.add_note(error, 'retry'), error.__notes__)
print(queue.Empty.with_traceback(error, None) is error)
