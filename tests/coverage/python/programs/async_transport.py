# Covers: stdlib.asyncio.BaseTransport stdlib.asyncio.ReadTransport stdlib.asyncio.WriteTransport stdlib.asyncio.Transport stdlib.asyncio.DatagramTransport stdlib.asyncio.SubprocessTransport
# Calls: stdlib.asyncio.BaseTransport.close stdlib.asyncio.BaseTransport.get_extra_info stdlib.asyncio.BaseTransport.get_protocol stdlib.asyncio.BaseTransport.is_closing stdlib.asyncio.BaseTransport.set_protocol stdlib.asyncio.DatagramTransport.abort stdlib.asyncio.DatagramTransport.close stdlib.asyncio.DatagramTransport.get_extra_info stdlib.asyncio.DatagramTransport.get_protocol stdlib.asyncio.DatagramTransport.is_closing stdlib.asyncio.DatagramTransport.sendto stdlib.asyncio.DatagramTransport.set_protocol stdlib.asyncio.ReadTransport.close stdlib.asyncio.ReadTransport.get_extra_info stdlib.asyncio.ReadTransport.get_protocol stdlib.asyncio.ReadTransport.is_closing stdlib.asyncio.ReadTransport.is_reading stdlib.asyncio.ReadTransport.pause_reading stdlib.asyncio.ReadTransport.resume_reading stdlib.asyncio.ReadTransport.set_protocol stdlib.asyncio.SubprocessTransport.close stdlib.asyncio.SubprocessTransport.get_extra_info stdlib.asyncio.SubprocessTransport.get_pid stdlib.asyncio.SubprocessTransport.get_pipe_transport stdlib.asyncio.SubprocessTransport.get_protocol stdlib.asyncio.SubprocessTransport.get_returncode stdlib.asyncio.SubprocessTransport.is_closing stdlib.asyncio.SubprocessTransport.kill stdlib.asyncio.SubprocessTransport.send_signal stdlib.asyncio.SubprocessTransport.set_protocol stdlib.asyncio.SubprocessTransport.terminate stdlib.asyncio.Transport.abort stdlib.asyncio.Transport.can_write_eof stdlib.asyncio.Transport.close stdlib.asyncio.Transport.get_extra_info stdlib.asyncio.Transport.get_protocol stdlib.asyncio.Transport.get_write_buffer_limits stdlib.asyncio.Transport.get_write_buffer_size stdlib.asyncio.Transport.is_closing stdlib.asyncio.Transport.is_reading stdlib.asyncio.Transport.pause_reading stdlib.asyncio.Transport.resume_reading stdlib.asyncio.Transport.set_protocol stdlib.asyncio.Transport.set_write_buffer_limits stdlib.asyncio.Transport.write stdlib.asyncio.Transport.write_eof stdlib.asyncio.Transport.writelines stdlib.asyncio.WriteTransport.abort stdlib.asyncio.WriteTransport.can_write_eof stdlib.asyncio.WriteTransport.close stdlib.asyncio.WriteTransport.get_extra_info stdlib.asyncio.WriteTransport.get_protocol stdlib.asyncio.WriteTransport.get_write_buffer_limits stdlib.asyncio.WriteTransport.get_write_buffer_size stdlib.asyncio.WriteTransport.is_closing stdlib.asyncio.WriteTransport.set_protocol stdlib.asyncio.WriteTransport.set_write_buffer_limits stdlib.asyncio.WriteTransport.write stdlib.asyncio.WriteTransport.write_eof stdlib.asyncio.WriteTransport.writelines
import asyncio


def exercise(action):
    try:
        print(action())
    except NotImplementedError as error:
        print(type(error).__name__, error.args)


def check(channel, info):
    print(type(channel).__name__, isinstance(channel, asyncio.BaseTransport))
    print(channel.get_extra_info('peer'), channel.get_extra_info('other', 'default'))
    info['peer'] = 'changed'
    print(channel.get_extra_info('peer'))
    exercise(lambda: channel.is_closing())
    exercise(lambda: channel.set_protocol(object()))
    exercise(lambda: channel.get_protocol())
    if isinstance(channel, asyncio.ReadTransport):
        exercise(lambda: channel.is_reading())
        exercise(lambda: channel.pause_reading())
        exercise(lambda: channel.resume_reading())
    if isinstance(channel, asyncio.WriteTransport):
        exercise(lambda: channel.set_write_buffer_limits(high=80, low=20))
        exercise(lambda: channel.get_write_buffer_limits())
        exercise(lambda: channel.get_write_buffer_size())
        exercise(lambda: channel.write(b'abc'))
        exercise(lambda: channel.writelines([b'a', b'b']))
        exercise(lambda: channel.can_write_eof())
        exercise(lambda: channel.write_eof())
        exercise(lambda: channel.abort())
    if isinstance(channel, asyncio.DatagramTransport):
        exercise(lambda: channel.sendto(b'packet', ('127.0.0.1', 443)))
        exercise(lambda: channel.abort())
    if isinstance(channel, asyncio.SubprocessTransport):
        exercise(lambda: channel.get_pid())
        exercise(lambda: channel.get_returncode())
        exercise(lambda: channel.get_pipe_transport(2))
        exercise(lambda: channel.send_signal(15))
        exercise(lambda: channel.terminate())
        exercise(lambda: channel.kill())
    exercise(lambda: channel.close())


info = {'peer': 'first'}
check(asyncio.BaseTransport(info), info)
info = {'peer': 'read'}
check(asyncio.ReadTransport(info), info)
info = {'peer': 'write'}
check(asyncio.WriteTransport(info), info)
info = {'peer': 'both'}
check(asyncio.Transport(info), info)
info = {'peer': 'packet'}
check(asyncio.DatagramTransport(info), info)
info = {'peer': 'process'}
check(asyncio.SubprocessTransport(info), info)


class RecordingTransport(asyncio.Transport):
    def write(self, data):
        print('one write', type(data).__name__, data)


channel = RecordingTransport()
print(channel.get_extra_info('missing'))
channel.writelines([b'a', bytearray(b'b'), memoryview(b'cd')])
channel.writelines(iter([b'1', b'2']))
channel.writelines([])
try:
    channel.writelines([b'a', 'text'])
except TypeError as error:
    print(type(error).__name__)
