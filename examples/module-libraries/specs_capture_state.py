"""Non-capturing status queries against the actual Linux media services.

These examples never call record() or camera.open(). They verify status and
normalization only; physical capture is explicitly unexercised below.
"""

CASES = {
    'audio/recorder': [
        ('status = m.recordingState()', None),
        ('status.pending', False),
        ('status.recording', False),
        ('status.samples', 0),
        ('status.failed', False),
        ('m.recordingState().recording', False),
    ],
    'camera/camera': [
        ('status = m.poll()', None),
        ('status.state', 'unavailable'),
        ('status.reason', ''),
        ('status.frame', 0),
        ('status.width', 0),
        ('status.height', 0),
        ('is_undefined(status.preview)', True),
        ('is_undefined(status.luma)', True),
        ('closed = m.close()', None),
        ('closed.state', 'unavailable'),
        ('closed.frame', 0),
    ],
}

UNEXERCISED = {
    'audio/recorder': 'Non-capturing recordingState() queries only. No microphone is opened; recording permission, capture, sample reads and recording lifetime remain unexercised without a controlled real input.',
    'camera/camera': 'Linux service.json selects unavailable.c, which returns state unavailable. These assertions exercise poll/close status normalization only; real open, camera frames, preview images and physical capture remain unimplemented on this Linux provider and unexercised here.',
}
