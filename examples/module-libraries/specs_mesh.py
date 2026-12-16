"""Temporary in-memory identities, private documents and local protocol checks."""

CASES = {
    'mesh/device': [
        ('provider = fixture("mesh-inputs.ts", "provider")', None),
        ('created = m.createDevice(provider)', None),
        ('created.ok', True),
        ('settings = m.writeDeviceSettings(created.identity)', None),
        ('reopened = m.readDeviceSettings(settings, provider)', None),
        ('reopened.ok', True),
        ('equal(created.identity.device.keyId, reopened.identity.device.keyId)', True),
        ('reopened.identity.release()', None),
        ('created.identity.release()', None),
        ('is_undefined(created.identity.exportPrivateKey())', True),
    ],
    'mesh/recovery': [
        ('keys = fixture("mesh-inputs.ts", "newKeys")', None),
        ('provider = fixture("mesh-inputs.ts", "provider")', None),
        ('record = m.writeRecovery({"keys": keys, "context": "ZX local example"})', None),
        ('restored = m.readRecovery(record, provider)', None),
        ('restored.ok', True),
        ('restored.recovery.context', 'ZX local example'),
        ('equal(keys.accountId, restored.recovery.keys.accountId)', True),
        ('m.readRecovery("", provider).ok', False),
    ],
    'mesh/client-id': [
        ('store = fixture("mesh-inputs.ts", "storage")', None),
        ('source = fixture("mesh-inputs.ts", "randomSource")', None),
        ('identifier = source()', None),
        ('write = store.write("client.id", identifier)', None),
        ('wait_write(write)', True),
        ('write.done()', True),
        ('identity = m.clientIdentity(store, source)', None),
        ('loaded = identity.poll()', None),
        ('loaded.state', 'ready'),
        ('equal(loaded.id, identifier)', True),
        ('removed = store.remove("client.id")', None),
        ('wait_write(removed)', True),
        ('removed.done()', True),
    ],
}

# No URL is configured and validation
# must fail before starting HTTP. Polling again must retain the terminal state.
for name, call in {
    'account-http': 'account(options, {"kind": "two-factor-status"})',
    'account-request': 'startAccountRequest(options, {"method": "GET", "path": "/api/v1/account"}, transport)',
    'backup-online': 'startOnlineBackupStatus(options, transport)',
    'blob': 'startBlobReadAuthorization(options, transport)',
    'http': 'login(options)',
    'login': 'startLogin(options, transport)',
    'records': 'startRecords(options, transport)',
    'records-http': 'records(options)',
    'rewards-http': 'rewards(options, "")',
    'social-http': 'social(options, {"kind": "friends"})',
    'sync-http': 'sync(options, None)',
}.items():
    steps = [('options = fixture("mesh-inputs.ts", "options")', None)]
    if 'transport' in call:
        steps.append(('transport = fixture("mesh-inputs.ts", "transport")', None))
    steps += [('request = m.' + call, None), ('result = request.poll()', None), ('result.state', 'error')]
    if name != 'backup-online':
        steps += [('result.code', 1)]
    steps += [('request.cancel().state', 'error'), ('request.poll().state', 'error'), ('options.release()', None)]
    CASES['mesh/' + name] = steps

FIXTURES = {key: ['examples/module-libraries/mesh-inputs.ts'] for key in CASES}
