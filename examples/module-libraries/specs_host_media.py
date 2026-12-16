"""Real audio decoding, dynamic provider binding and a compiled embedded child.

Audio decoding/release uses the generated nonzero PCM tone without playing it.
Microphone capture and camera frames remain unexercised on this Linux fixture.
"""

CASES = {
    'audio/audio': [
        ('tone = fixture("host-inputs.ts", "toneResource")', None),
        ('m.duration(tone)', 0.5),
        ('bytes = fixture("host-inputs.ts", "toneBytes")', None),
        ('load = m.load(bytes)', None),
        ('loaded = load.poll()', None),
        ('loaded.state', 'ready'),
        ('m.duration(loaded.sound)', 0.5),
        ('m.release(loaded.sound)', None),
        ('m.duration(loaded.sound)', 0),
        ('invalid = m.load([])', None),
        ('invalid.poll().state', 'failed'),
        ('invalid.cancel()', None),
        ('invalid.poll().state', 'failed'),
        ('m.isPlaying(0)', False),
    ],
    'host/host': [
        ('fixture("host-inputs.ts", "declareProviders")', None),
        ('storage = m.service("storage")', None),
        ('ready = fixture("host-inputs.ts", "parse", storage(\'{"op":"ready","namespace":"sdk-host-example"}\'))', None),
        ('ready.ok', True), ('ready.ready', True),
        ('window = m.valueService("host")', None),
        ('window(["open", 2, 2, "SDK host example"])', True),
        ('window(["getTitle", 0, 0, None])', 'SDK host example'),
        ('window(["present", 2, 2, [4278190335, 16711935, 65535, 4294967295]])', True),
        ('window(["pixel", 0, 0, None])', 16711680),
        ('window(["pixel", 1, 0, None])', 65280),
        ('window(["pixel", 0, 1, None])', 255),
        ('window(["title", 0, 0, "Updated SDK host"])', True),
        ('window(["getTitle", 0, 0, None])', 'Updated SDK host'),
        ('window(["close", 0, 0, None])', True),
        ('is_undefined(window(["getTitle", 0, 0, None]))', True),
    ],
    'embedded-app/embedded': [
        ('path = fixture("host-inputs.ts", "embeddedPath")', None),
        ('broker = cell("actual broker reply")', None),
        ('app = m.openEmbeddedFile(path, broker.read, [])', None),
        ('is_undefined(app)', False),
        ('app.identity.id', 'sdk-example-guest'),
        ('app.identity.name', 'SDK example guest'),
        ('app.command("increment")', '1'),
        ('app.command("increment")', '2'),
        ('app.command("broker round trip")', 'actual broker reply'),
        ('is_undefined(m.openEmbeddedFile(path, broker.read, ["sdk-example-guest"]))', True),
        ('app.close()', None),
        ('app.close()', None),
        ('is_undefined(app.command("increment"))', True),
    ],
}

FIXTURES = {
    'audio/audio': ['examples/module-libraries/host-inputs.ts', 'examples/module-libraries/fixtures/runtime-tone.wav'],
    'host/host': ['examples/module-libraries/host-inputs.ts', 'examples/module-libraries/fixtures/runtime-tone.wav'],
    'embedded-app/embedded': ['examples/module-libraries/host-inputs.ts', 'examples/module-libraries/embedded-guest.tsx', 'examples/module-libraries/state.c', 'examples/module-libraries/fixtures/runtime-tone.wav'],
}
