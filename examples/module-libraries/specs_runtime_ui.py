"""Real bounded audio playback and WASM-4 cartridge execution.

The WAV contains 8000 signed 16-bit mono PCM samples at 16000 Hz, generated as
round(5000 * sin(2*pi*440*i/16000)); zero playback gain keeps the test quiet.
Assertions and selected SDK calls remain in each of the six frontends.
"""

CASES = {
    'cui/cui': [
        ('surface = m.create("sdk-example-host")', None),
        ('value = cell(20)', None),
        ('panel = m.view(surface, lambda: value.write(m.slider(surface, "gain", "Gain", value.read(), 0, 100)))', None),
        ('panel.props.onFrame(16)', True),
        ('value.read()', 20),
        ('controls = panel.children[1]()', None),
        ('controls[0].props.type', 'range'),
        ('controls[0].props.value', 20),
        ('controls[0].props.onInput("70")', True),
        ('panel.props.onFrame(32)', True),
        ('value.read()', 70),
        ('updated = panel.children[1]()', None),
        ('updated[0].props.value', 70),
        ('updated[0].props.onInput("150")', True),
        ('panel.props.onFrame(48)', True),
        ('value.read()', 100),
        ('picture = panel.children[0]()', None),
        ('picture.tag', 'img'),
    ],
    'scroll/index': [
        ('before = fixture("runtime-inputs.ts", "bounds", "sdk-scroll-content")', None),
        ('m.scrollBy(40, "sdk-scroll-port")', True),
        ('scrolled = fixture("runtime-inputs.ts", "bounds", "sdk-scroll-content")', None),
        ('equal(scrolled.y, before.y)', False),
        ('m.scrollBy(-40, "sdk-scroll-port")', True),
        ('restored = fixture("runtime-inputs.ts", "bounds", "sdk-scroll-content")', None),
        ('equal(restored.y, before.y)', True),
        ('m.scrollBy(10, "missing-sdk-scroll-port")', False),
        ('m.scrollBy(0.5, "sdk-scroll-port")', False),
        ('m.scrollBy(10, "")', False),
        ('m.scrollBy(-2147483649, "sdk-scroll-port")', False),
    ],
    'gdx/audio': [
        ('resource = fixture("runtime-inputs.ts", "toneResource")', None),
        ('sound = m.audio.newSound(resource)', None),
        ('voice = sound.loop(0)', None),
        ('equal(voice, -1)', False),
        ('fixture("runtime-inputs.ts", "voicePlaying", voice)', True),
        ('sound.pause(voice)', None),
        ('fixture("runtime-inputs.ts", "voicePlaying", voice)', False),
        ('sound.resume(voice)', None),
        ('fixture("runtime-inputs.ts", "voicePlaying", voice)', True),
        ('sound.setVolume(voice, 0)', None),
        ('sound.stop(voice)', None),
        ('fixture("runtime-inputs.ts", "voicePlaying", voice)', False),
        ('sound.dispose()', None),
        ('sound.dispose()', None),
        ('music = m.audio.newMusic(resource)', None),
        ('music.setVolume(0)', None),
        ('music.getVolume()', 0),
        ('music.setLooping(True)', None),
        ('music.isLooping()', True),
        ('music.play()', None),
        ('music.isPlaying()', True),
        ('music.pause()', None),
        ('music.isPlaying()', False),
        ('music.play()', None),
        ('music.isPlaying()', True),
        ('music.stop()', None),
        ('music.isPlaying()', False),
        ('music.setLooping(False)', None),
        ('music.isLooping()', False),
        ('music.dispose()', None),
    ],
    'wasm4/index': [
        ('cart = fixture("runtime-cart.c", "cartridge")', None),
        ('m.play("sdk-bounded-example", cart.update, cart.start)', None),
        ('then_equal(cart.completed(), "2,1,1,0,1,1,0,0")', None),
    ],
}

FIXTURES = {
    'cui/cui': ['examples/module-libraries/state.c'],
    'scroll/index': ['examples/module-libraries/runtime-inputs.ts',
                     'examples/module-libraries/fixtures/runtime-tone.wav'],
    'gdx/audio': ['examples/module-libraries/runtime-inputs.ts',
                  'examples/module-libraries/fixtures/runtime-tone.wav'],
    'wasm4/index': ['examples/module-libraries/runtime-cart.c',
                    'modules/wasm4/provider.c', 'modules/wasm4/player.c',
                    'modules/wasm4/console.c', 'modules/wasm4/storage.c',
                    'modules/wasm4/audio.c', 'modules/wasm4/synth.h'],
}

HOSTED = {'cui/cui', 'scroll/index'}
HOSTED_VIEWS = {'scroll/index': 'scrollViewport'}

UNEXERCISED = {}
