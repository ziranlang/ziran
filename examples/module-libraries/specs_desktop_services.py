"""Real bounded PTY, isolated desktop reads and private-window tray behavior.

Only private hosted windows are hidden/restored. No chooser, app launch,
association change, tray publication, real desktop capture or mouse is used.
"""
HOSTED = {'desktop/desktop', 'tray/tray'}

CASES = {'terminal/terminal': [('m.capabilities().pty', True),
                       ('m.writeConfig("SDK isolated terminal config")', True),
                       ('m.readConfig()', 'SDK isolated terminal config'),
                       ('m.writeSession("SDK isolated terminal session")', True),
                       ('m.readSession()', 'SDK isolated terminal session'),
                       ('pool = m.create()', None),
                       ('cwd = fixture("scratch-inputs.ts", "scratch", "")', None),
                       ('id = m.open(pool, "/bin/sh", cwd, "printf \'\\\\033]0;SDK PTY\\\\007ZX PTY '
                        'verified\\\\n\'; exit 7", 64)',
                        None),
                       ('finished = fixture("entries/terminal_terminal/inputs.ts", "waitForExit", '
                        'm.poll, pool, id)',
                        None),
                       ('state = m.poll(pool, id)', None),
                       ('found = m.find(pool, id, "ZX PTY verified", 1)', None),
                       ('m.close(pool, id)', None),
                       ('closed = m.poll(pool, id)', None),
                       ('m.dispose(pool)', None),
                       ('equal(id, 0)', False),
                       ('finished', True),
                       ('state.status', 7),
                       ('state.title', 'SDK PTY'),
                       ('found', True),
                       ('equal(closed, None)', True)],
 'desktop/desktop': [('m.desktopCapabilities().activity', True),
                     ('activity = m.desktopActivity()', None),
                     ('activity.ok', True),
                     ('is_undefined(activity.idleMs)', False),
                     ('is_undefined(activity.elapsedMs)', False),
                     ('is_undefined(activity.awakeMs)', False),
                     ('m.desktopCapabilities().volumes', True),
                     ('volumes = m.desktopVolumes({"op": "volumes"})', None),
                     ('volumes.ok', True),
                     ('volumes.volumes[0].path', '/'),
                     ('volumes.volumes[0].removable', False),
                     ('equal(volumes.volumes[0].size, 0)', False),
                     ('artwork = m.desktopArtwork({"op": "icon", "path": "/", "size": 32})', None),
                     ('artwork.ok', True),
                     ('artwork.image.mime', 'image/png'),
                     ('m.desktopRequest({"op": "release", "image": artwork.image}).ok', True),
                     ('m.desktopArtwork({"op": "icon", "path": "/", "size": 0}).error', 'invalid'),
                     ('m.desktopHandlers({"op": "handlers", "path": "relative"}).error', 'invalid')],
 'tray/tray': [('m.trayCapabilities().window', True),
               ('m.showTray({"id": "Invalid", "title": "SDK example", "menu": []}).error', 'invalid'),
               ('m.showTray({"id": "sdk-example", "title": "SDK example", "menu": [{"id": "same", '
                '"label": "First"}, {"id": "same", "label": "Second"}]}).error',
                'invalid'),
               ('m.showTray({"id": "sdk-example", "title": "SDK example", "menu": [{"id": "checked", '
                '"label": "Checked", "checked": True}]}).error',
                'invalid'),
               ('hidden = m.setWindowVisible(False)', None),
               ('restored = m.setWindowVisible(True)', None),
               ('hidden.ok', True),
               ('restored.ok', True),
               ('m.hideTray().ok', True),
               ('events = m.trayEvents()', None),
               ('events.ok', True),
               ('events.visible', False),
               ('length(events.events)', 0)]}

FIXTURES = {
    'terminal/terminal': ['examples/module-libraries/entries/terminal_terminal/inputs.ts',
                          'examples/module-libraries/scratch-inputs.ts'],
}
UNEXERCISED = {
    'tray/tray': 'Window visibility and request validation exercised on private Xvfb. Publishing an icon and receiving menu activations requires an actual private StatusNotifier watcher; none is started and the owner session bus is never used for publication.',
    'desktop/desktop': 'Volumes and directory icon read/release exercised. Choosers, opening applications, terminal launch and default-association changes are intentionally unexercised because they have machine integration side effects.',
}
