"""Additional real offline services, isolated by verify.py's XDG directories.

Fixed keys/nonces below are public example vectors, never stored credentials.
No transports are substituted and no network or desktop operations are used.
"""

CASES = {
    'process/command': [
        ('m.env("ZX_EXAMPLE_TOKEN")', 'ZX environment example'),
        ('equal(m.env("ZX_EXAMPLE_EMPTY"), None)', True),
        ('equal(m.env("invalid=name"), None)', True),
    ],
    'process/node': [
        ('m.process.env["ZX_EXAMPLE_TOKEN"]', 'ZX environment example'),
        ('m.process.env["ZX_EXAMPLE_EMPTY"]', ''),
        ('m.process.stdout.write("SDK process output verified")', True),
    ],
    'process/async-hooks': [
        ('context = construct(m.AsyncLocalStorage)', None),
        ('is_undefined(context.getStore())', True),
        ('context.run(42, context.getStore)', 42),
        ('is_undefined(context.getStore())', True),
        ('context.run("second context", context.getStore)', 'second context'),
        ('is_undefined(context.getStore())', True),
    ],
    'app/links': [
        ('m.installedLinksContract.name', 'xyz.waozi.habits.links'),
        ('m.linkVersion', 1),
        ('m.linkEndpoints.links', 'habits.v1.links.read'),
        ('m.validLinkName("notes.v1")', True),
        ('m.validLinkName("café 😀")', False),
        ('m.roundSeconds("009")', 9),
        ('m.validLinks({"revision": "café 😀", "targets": [], "days": []})', True),
        ('m.validLinks({"revision": "", "targets": [], "days": []})', False),
        ('change = {"base": "café 😀", "id": "edit", "session_id": "row", "deleted": False, "rounds": [7, 8]}', None),
        ('wire = m.encodeLinkEdit(change)', None),
        ('wire', '{"base":"café 😀","id":"edit","session_id":"row","deleted":false,"rounds":[7,8]}'),
        ('m.decodeLinkReceipt("{\\\"status\\\":\\\"ok\\\",\\\"data\\\":{\\\"revision\\\":\\\"café 😀\\\"}}").revision', 'café 😀'),
        ('m.decodeLinkRead("{").status', 'failed'),
    ],
    'app/installed': [
        (r'identity = m.installedApi("{\"id\":\"sdk.notes\",\"api\":2}", "sdk.notes")', None),
        ('identity.id', 'sdk.notes'),
        ('identity.api', 2),
        (r'is_undefined(m.installedApi("{\"id\":\"other\",\"api\":2}", "sdk.notes"))', True),
        (r'is_undefined(m.installedApi("{\"id\":\"sdk.notes\",\"api\":1.5}", "sdk.notes"))', True),
    ],
    'sqlite/sqlite': [
        ('database = m.open("sdk-services")', None),
        ('database.ready()', True),
        ('database.exec("CREATE TEMP TABLE example (id INTEGER PRIMARY KEY, text TEXT, count INTEGER)")', None),
        ('database.run("INSERT INTO example VALUES (?, ?, ?)", [1, "ZX SQLite", 42])', 1),
        ('database.query("SELECT text, count FROM example WHERE id = ?", [1])[0].text', 'ZX SQLite'),
        ('database.exec("BEGIN")', None),
        ('database.run("UPDATE example SET count = ? WHERE id = ?", [7, 1])', 1),
        ('database.exec("ROLLBACK")', None),
        ('database.query("SELECT count FROM example WHERE id = ?", [1])[0].count', 42),
        ('database.close()', None),
    ],
    'storage/documents': [
        ('documents = m.documents("sdk-services")', None),
        ('documents.ready()', True),
        ('documents.failed()', False),
        ('write = documents.write("note", "ZX durable documents")', None),
        ('wait_write(write)', True),
        ('write.done()', True),
        ('write.failed()', False),
        ('documents.read("note").text', 'ZX durable documents'),
        ('conflict = documents.writeIf("note", "wrong revision", {"text": "older text"})', None),
        ('wait_write(conflict)', True),
        ('conflict.conflict()', True),
        ('documents.read("note").text', 'ZX durable documents'),
        ('update = documents.writeIf("note", "edited", {"text": "ZX durable documents"})', None),
        ('wait_write(update)', True),
        ('update.done()', True),
        ('documents.read("note").text', 'edited'),
        ('remove = documents.remove("note")', None),
        ('wait_write(remove)', True),
        ('remove.done()', True),
        ('documents.read("note").missing', True),
    ],
    'private-storage/scope': [
        ('tree = {"desktopDirectory": "sdk-services-private", "browserMount": "sdk-services-private"}', None),
        ('documents = m.privateDocuments(tree, ["notes"])', None),
        ('documents.ready()', True),
        ('write = documents.write("example", "ZX private documents")', None),
        ('write.done()', True),
        ('documents.read("example").text', 'ZX private documents'),
        ('update = documents.writeIf("example", "edited", {"text": "ZX private documents"})', None),
        ('update.done()', True),
        ('documents.read("example").text', 'edited'),
        ('remove = documents.remove("example")', None),
        ('remove.done()', True),
        ('documents.read("example").missing', True),
    ],
    'mesh/account': [
        ('m.buildTwoFactorActionBody("123456", False)', '{"code":"123456"}'),
        ('m.buildTwoFactorActionBody("123456", True)', '{"code":"123456","revoke_other_sessions":true}'),
    ],
    'mesh/envelope': [
        ('public_bytes = [90, 88, 33]', None),
        ('secret = [7, 42, 9]', None),
        ('keys = {"public_key": public_bytes, "secret_key": secret}', None),
        ('m.encryptionPublicHex(keys)', '5a5821'),
        ('m.clearEncryptionKeys(keys)', None),
        ('secret[0]', 0),
        ('secret[1]', 0),
        ('public_bytes[2]', 0),
        ('length(keys.public_key)', 0),
        ('length(keys.secret_key)', 0),
    ],
    'mesh/oqs': [
        ('provider = m.mlKem768Provider()', None),
        ('keys = provider.keygen()', None),
        ('length(keys.public_key)', 1184),
        ('length(keys.secret_key)', 2400),
        ('encapsulated = provider.encapsulate(keys.public_key)', None),
        ('length(encapsulated.ciphertext)', 1088),
        ('secret = provider.decapsulate(encapsulated.ciphertext, keys.secret_key)', None),
        ('length(secret)', 32),
    ] + [
        (f'equal(secret[{index}], encapsulated.shared_secret[{index}])', True)
        for index in range(32)
    ],
}

# These have not been authored yet; none is counted as a passing example.
UNEXERCISED = {
    'process/timers-promises': 'Needs await rendering to observe real settlement.',
    'process/fs-promises': 'Needs await rendering to observe completed file I/O.',
    'process/os': 'Needs a portable assertion for real host identity/path facts.',
    'storage/accounts': 'Needs a real document client import alongside this scoped adapter.',
    'storage/client': 'Needs a real transport binding, without fabricated replies.',
    'assets/assets': 'Needs a packaged real resource fixture.',
    'files/text': 'Real picker integration requires a private interactive fixture.',
    'files/transfer': 'Real import/export requires a private interactive fixture.',
    'tasks/tasks': 'Needs an explicit embedding with image resolver/executor and a bounded ZX child fixture.',
    'http/text': 'Needs bounded local HTTP transport fixture.',
    'server/server': 'Needs a bounded real local listener/request fixture.',
}

for _entry in ('account-http', 'account-request', 'backup-online', 'blob',
               'http', 'login', 'records', 'records-http', 'rewards-http',
               'social-http', 'sync-http'):
    UNEXERCISED['mesh/' + _entry] = 'Needs real protocol transport prerequisites; no substituted transport or network replies.'
UNEXERCISED['mesh/client-id'] = 'Needs a real document client and random source imported alongside this adapter.'
for _entry in ('device', 'recovery'):
    UNEXERCISED['mesh/' + _entry] = 'Needs a real ML-DSA provider imported alongside the adapter; no substituted key provider.'

CASES.update({'mesh/keys': [("m.publicId('000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f404142434445464748494a4b4c4d4e4f505152535455565758595a5b5c5d5e5f606162636465666768696a6b6c6d6e6f707172737475767778797a7b7c7d7e7f808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9fa0a1a2a3a4a5a6a7a8a9aaabacadaeafb0b1b2b3b4b5b6b7b8b9babbbcbdbebfc0c1c2c3c4c5c6c7c8c9cacbcccdcecfd0d1d2d3d4d5d6d7d8d9dadbdcdddedfe0e1e2e3e4e5e6e7e8e9eaebecedeeeff0f1f2f3f4f5f6f7f8f9fafbfcfdfeff000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f')",
                '0305c2e8771f9da8bdea86947336b21ff9475fa343831b72edcc36c8e6396a8a'),
               ('is_undefined(m.publicId("5a58"))', True)],
 'mesh/record': [("metadata = {'account_id': "
                  "'4a1b3e74813dd07620d955bfd7adc758e3205424bdaf0823b422053b059cefdf', 'app_id': "
                  "'sdk.notes', 'collection': 'private.notes', 'id': 'one', 'schema': 'notes.v1'}",
                  None),
                 ("header = {'account_id': "
                  "'4a1b3e74813dd07620d955bfd7adc758e3205424bdaf0823b422053b059cefdf', 'app_id': "
                  "'sdk.notes', 'collection': 'private.notes', 'id': 'one', 'schema': 'notes.v1', "
                  "'key_id': 'example-key'}",
                  None),
                 ('key = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, '
                  '20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31]',
                  None),
                 ('nonce = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, '
                  '20, 21, 22, 23]',
                  None),
                 ('m.recordAAD(metadata)',
                  '{"account_id":"4a1b3e74813dd07620d955bfd7adc758e3205424bdaf0823b422053b059cefdf","app_id":"sdk.notes","collection":"private.notes","id":"one","schema":"notes.v1"}'),
                 ('encoded = m.sealRecordV1(header, key, nonce, [90, 88, 33])', None),
                 ('opened = m.openRecordV1(metadata, key, encoded)', None),
                 ('opened.plaintext[1]', 88),
                 ('opened.nonce[23]', 23),
                 ('opened.key_id', 'example-key'),
                 ('second = m.sealRecordV2(header, key, nonce, [90, 88, 33])', None),
                 ('decoded = m.openRecordV2(metadata, key, second, 1024)', None),
                 ('decoded.plaintext[2]', 33),
                 ('decoded.schema', 'notes.v1')]})

FIXTURES = {
    "app/links": ["modules/app/links-core.c", "modules/app/links-installed.c", "modules/app/links.types.d.ts", "modules/app/links.ts", "modules/rpc/reply.c", "src/zx/json.c"],
}
