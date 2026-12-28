from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import heap_buffers


class AndroidHeapBuffers(unittest.TestCase):
    def test_heap_backing_and_cursor_state(self):
        cases = [dict(batch=True, api='java.nio.ByteBuffer.' + api, setup=setup, expression=expression)
                 for api, setup, expression in (
                     ('allocateDirect(int)', '', 'java.nio.ByteBuffer.allocateDirect(9).capacity()'),
                     ('allocate(int)', '', 'java.nio.ByteBuffer.allocate(9).capacity()'),
                     ('getInt()', 'var b=java.nio.ByteBuffer.wrap(new byte[]{1,2,3,4});',
                      'b.getInt()+"/"+b.position()'),
                     ('asShortBuffer()', 'var b=java.nio.ByteBuffer.wrap(new byte[]{1,2,3,4});',
                      'b.order(java.nio.ByteOrder.LITTLE_ENDIAN).asShortBuffer().get()'))]
        with TemporaryDirectory() as tmp:
            directory = Path(tmp).resolve()
            probe = heap_buffers.build(directory, cases)['probes']['HeapBuffers0']
            self.assertEqual(probe['ids'][:3], ['java/nio/ByteBuffer#allocate(I)Ljava/nio/ByteBuffer;',
                                               'java/nio/ByteBuffer#getInt()I',
                                               'java/nio/ByteBuffer#asShortBuffer()Ljava/nio/ShortBuffer;'])
            self.assertEqual(probe['output'].splitlines(), ['9', '16909060/4', '513', 'true', '1', 'true',
                                                           'false', '5', '1', '2', '2', '1', '2', '4', '3', '2', '1/1'])
            for owner in heap_buffers.OWNERS:
                self.assertFalse((directory / 'patch' / (owner + '.class')).exists())
            for folder in ('sdk', 'classes'):
                self.assertTrue((directory / folder / 'HeapBuffers0.class').is_file())
