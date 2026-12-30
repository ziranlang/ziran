"""Only the explicit HeadlessDesktop contract. No physical playback or capture."""
G = 'com.badlogic.gdx.'
AUDIO = G+'Audio'
SOUND, MUSIC, DEVICE, RECORDER = (G+'audio.'+name for name in ('Sound','Music','AudioDevice','AudioRecorder'))


def observations():
    yield AUDIO, 'getAvailableOutputDevices()', '', 'a.getAvailableOutputDevices().length'
    for name in ('null','"missing"'):
        yield AUDIO, 'switchOutputDevice(java.lang.String)', '', f'a.switchOutputDevice({name})'
    for mono in ('true', 'false'):
        for owner, kind, call in ((DEVICE, 'AudioDevice', 'd.getLatency()'), (RECORDER, 'AudioRecorder', 'd!=null')):
            setup = f'var d=a.new{kind}(44100,{mono}); '
            yield AUDIO, f'new{kind}(int,boolean)', setup, f'd!=a.new{kind}(44100,{mono})'
            yield owner, 'dispose()', setup+'d.dispose(); d.dispose(); ', call
        device = f'var d=a.newAudioDevice(22050,{mono}); '
        yield DEVICE, 'isMono()', device, 'd.isMono()'
        yield DEVICE, 'getLatency()', device, 'd.getLatency()'
        for method, args, value in [('pause','',''),('resume','',''),('setVolume','float','0.5f')]:
            yield DEVICE, f'{method}({args})', device+f'd.{method}({value}); ', 'd.isMono()+"/"+d.getLatency()'
        for kind in ('short','float'):
            samples = 'var v=new '+kind+'[]{1,-2,3,4}; '
            yield DEVICE, f'writeSamples({kind}[],int,int)', device+samples+'d.writeSamples(v,1,2); ', 'v[1]==-2 && v[2]==3'
        recorder = f'var d=a.newAudioRecorder(44100,{mono}); '
        yield RECORDER, 'read(short[],int,int)', recorder+'var v=new short[]{7,-8,9,10}; d.read(v,1,2); ', 'v[0]+"/"+v[1]+"/"+v[2]+"/"+v[3]'
    sound = 'var s=a.newSound(Gdx.files.internal("silent.wav")); '
    for method in ('play','loop'):
        for args, values in [('', ''),('float','0.25f'),('float,float,float','0.25f,1.5f,-0.5f')]:
            yield SOUND, f'{method}({args})', sound, f's.{method}({values})'
    for method in ('pause','resume','stop'):
        for args, value in [('', ''), ('long','id')]:
            yield SOUND, f'{method}({args})', sound+f'var id=s.loop(); s.{method}({value}); ', 's.play()'
    for method, args, value in [('setVolume','float','0.3f'), ('setPitch','float','1.2f'), ('setPan','float,float','-1f,0.7f'), ('setLooping','boolean','true')]:
        yield SOUND, f'{method}(long,{args})', sound+f'var id=s.play(); s.{method}(id,{value}); ', 's.loop()'
    music = 'var m=a.newMusic(Gdx.files.internal("silent.ogg")); '
    def observe(method):
        call = f'm.{method}()'
        return f'NumberUtils.floatToRawIntBits({call})' if method.startswith('get') else call

    for method in ('isPlaying','isLooping','getVolume','getPosition'):
        yield MUSIC, method+'()', music, observe(method)
    for method, args, value, result in [('play','','','isPlaying'),('pause','','','isPlaying'),('stop','','','isPlaying'),
            ('setLooping','boolean','true','isLooping'),('setPosition','float','5f','getPosition'),
            ('setVolume','float','0.9f','getVolume'),('setPan','float,float','-1f,0.4f','getVolume'),
            ('setOnCompletionListener',MUSIC+'$OnCompletionListener','null','isPlaying')]:
        yield MUSIC, f'{method}({args})', music+f'm.play(); m.{method}({value}); ', observe(result)
