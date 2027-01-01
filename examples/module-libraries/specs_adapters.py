"""Real offline adapter behavior rendered in six frontends.

No empty cases: not-authored cases and host prerequisites are listed in
UNEXERCISED and do
not produce PASS markers. Device-secret is owned by the crypto helper.
"""

FIXTURES = {name: ['examples/module-libraries/scratch-inputs.ts']
            for name in ('process/process', 'process/folders', 'process/fs')}
FIXTURES['records/keymap'] = ['modules/records/keymap.h', 'modules/records/lru.h']

CASES = {
    'process/path': [
        ('m.basename("/var/log/ziran.txt")', 'ziran.txt'),
        ('m.dirname("/var/log/ziran.txt")', '/var/log'),
        ('m.extname("ziran.txt")', '.txt'),
        ('m.join("/var", "log", "../lib")', '/var/lib'),
        ('m.relative("/var/log", "/var/lib")', '../lib'),
        ('m.relativeLexical("/var//log/.", "/var/lib/../é")', "../lib/../é"),
        ('m.relativeLexical("/a/b", "/a")', ".."),
        ('m.relativeLexical("/", "/")', ""),
    ],
    'process/seccomp': [
        ('program = m.filter("x86_64", [{"call": 41, "tests": [{"argument": 0, "compare": "!=", "value": 1}]}], 1, "allow", True)', None),
        ('program.length', 104),
        ('program[12]', 62), ('program[48]', 21), ('program[52]', 41),
        ('bad = fixture("callbacks.c", "attempt", lambda: m.filter("aarch64", [{"call": 1, "tests": [{"argument": 6, "compare": "==", "value": 0}]}], 1, "allow"))', None),
        ('bad[0]', False), ('bad[1]', "seccomp filter: arguments have the numbers 0 to 5"),
    ],
    'process/util': [
        ('m.isDeepStrictEqual({"rows": [1, 2]}, {"rows": [1, 2]})', True),
        ('m.isDeepStrictEqual([1, 2], [2, 1])', False),
        ('m.isDeepStrictEqual(1, "1")', False),
    ],
    'process/process': [
        ('root = fixture("scratch-inputs.ts", "scratch", "")', None),
        ('absent = fixture("scratch-inputs.ts", "scratch", "adapters-absent-file")', None),
        ('m.access(root)', True),
        ('m.access(absent)', False),
    ],
    # The checks have no terminal; tests/terminal_list.py uses one.
    'process/console': [
        ('m.open("")', False), ('m.close()', None), ('m.size() == None', True),
    ],
    'process/folders': [
        ('root = fixture("scratch-inputs.ts", "scratch", "adapters-folders")', None),
        ('one = fixture("scratch-inputs.ts", "scratch", "adapters-folders/one")', None),
        ('two = fixture("scratch-inputs.ts", "scratch", "adapters-folders/one/two")', None),
        ('note = fixture("scratch-inputs.ts", "scratch", "adapters-folders/one/note")', None),
        ('three = fixture("scratch-inputs.ts", "scratch", "adapters-folders/three")', None),
        ('fixture("ziran/process/fs", "mkdirSync", two, {"recursive": True})', None),
        ('fixture("ziran/process/fs", "writeFileSync", note, "ZX")', None),
        ('m.copy(one, three, {"recursive": True})', None),
        ('found = m.walk(root, {"depth": 1})', None),
        ('found.truncated', False),
        ('found.entries[4].folder', False), ('found.entries[5].folder', True),
        ('first = m.walk(root, {"entries": 1})', None),
        ('first.entries[0].folder', True), ('first.truncated', True),
        ('m.resolve("/no-such/./folder")', '/no-such/folder'),
        ('fixture("ziran/process/fs", "rmSync", root, {"recursive": True})', None),
    ],
    'process/fs': [
        ('path = fixture("scratch-inputs.ts", "scratch", "adapters-file.txt")', None),
        ('m.writeFileSync(path, "ZX adapters", "utf8")', None),
        ('m.appendFileSync(path, " verified", "utf8")', None),
        ('m.readFileSync(path, "utf8")', 'ZX adapters verified'),
        ('m.statSync(path).size', 20),
        ('m.unlinkSync(path)', None),
        ('m.existsSync(path)', False),
    ],
    'app/protocol': [
        ('app = {"identity": {"id": "sdk.adapters", "name": "SDK adapters", "icon": ""}}', None),
        ('response = m.dispatch(app, {"mode": 1})', None),
        ('response.identity.id', 'sdk.adapters'),
        ('response.minimumApi', 1),
    ],
    'records/order': [
        ('order = m.orderedIndices(["beta", "alpha", "alpha"])', None),
        ('order[0]', 1), ('order[1]', 2), ('order[2]', 0),
    ],
    'records/keymap': [
        ('one = m.recentSlots([], 2, -1)', None),
        ('one[0]', 0),
        ('two = m.recentSlots(one, 2, -1)', None),
        ('two[0]', 1),
        ('hit = m.recentSlots(two, 2, 0)', None),
        ('hit[0]', 0), ('hit[1]', 1), ('two[0]', 1),
        ('m.recentSlots(hit, 2, -1)[0]', 1),
        ('m.recentSlots([0, 0], 2, 0) is None', True),
        ('m.recentSlots([0], 2, 1) is None', True),
        ('map = m.create(lambda key: key.code, lambda stored, query: stored.name == query.name)', None),
        ('first = {"name": "first", "code": 7}', None),
        ('other = {"name": "other", "code": 7}', None),
        ('m.put(map, first, None).found', False),
        ('m.lookup(map, first).found', True),
        ('m.lookup(map, first).value is None', True),
        ('m.put(map, {"name": "first", "code": 7}, 31).found', True),
        ('first.name = "changed"', None),
        ('first.code = 997', None),
        ('m.lookup(map, {"name": "changed", "code": 7}).value', 31),
        ('m.put(map, other, 19).found', False),
        ('m.size(map)', 2),
        ('m.entries(map)[0][0].name', 'changed'),
        ('m.entries(map)[1][1]', 19),
        ('copy = m.copy(map)', None),
        ('m.lookup(copy, {"name": "changed", "code": 7}).value', 31),
        ('m.erase(map, {"name": "changed", "code": 7}).value', 31),
        ('m.lookup(map, {"name": "changed", "code": 7}).found', False),
        ('m.size(copy)', 2),
        ('m.clear(map)', None),
        ('m.size(map)', 0),
    ],
    'records/records': [
        ('m.unsignedInteger("42")', 42),
        ('text = m.recordSet("", 7, 42)', None),
        ('m.recordGet(text, 7)', 42),
        ('m.recordGet(text, 8)', 0),
        ('m.recordGet(m.recordSet(text, 7, 9), 7)', 9),
        ('m.metaGet(m.metaSet("1,2,3", 1, 42), 1)', 42),
    ],
    'sync/outbox': [
        ('box = m.emptyOutbox()', None),
        ('m.validOutbox(box)', True),
        ('first = m.enqueue(box, [{"collection": "notes", "id": "one", "document": "first"}])', None),
        ('first.writes[0].sequence', 1),
        ('edited = m.enqueue(first, [{"collection": "notes", "id": "one", "document": "edited"}])', None),
        ('stale = m.acknowledge(edited, [1])', None),
        ('stale.writes[0].document', 'edited'),
        ('stale.writes[0].sequence', 2),
        ('done = m.acknowledge(stale, [2])', None),
        ('done.next', 3),
        ('m.validOutbox(done)', True),
    ],
    'sync/inbox': [
        ('inbox = m.createInbox(0)', None),
        ('inbox.progress().complete', False),
        ('inbox.stage("", {"version": 1, "cursor": "", "records": [{"collection": "notes", "id": "one", "document": "download", "updated_at": 1, "deleted_at": 0}]})', True),
        ('inbox.progress().complete', True),
        ('inbox.records()[0].document', 'download'),
    ],
    'rpc/reply': [
        ('m.replyStatus({"status": "conflict"})', 'conflict'),
        ('m.reply("not json").status', 'failed'),
    ],
    'namespace/directory': [
        ('rows = m.sortFiles([{"name": "b.txt", "kind": "file", "size": 1, "link": False, "id": "b", "revision": "1", "modified": 0, "mode": 420}, {"name": "a.txt", "kind": "file", "size": 9, "link": False, "id": "a", "revision": "1", "modified": 0, "mode": 420}, {"name": "z", "kind": "directory", "size": 0, "link": False, "id": "z", "revision": "1", "modified": 0, "mode": 493}], {"sort": "size"})', None),
        ('rows[0].name', 'z'), ('rows[1].name', 'b.txt'), ('rows[2].name', 'a.txt'),
    ],
    'mesh/url': [
        ('m.urlValid("https://ziran.run")', True),
        ('m.urlValid("http://ziran.run")', False),
        ('m.normalizeUrl("localhost:8080")', 'http://localhost:8080'),
        ('m.joinUrl("https://ziran.run", "/api")', 'https://ziran.run/api'),
        ('m.joinWebSocketUrl("https://ziran.run", "/events")', 'wss://ziran.run/events'),
    ],
    'mesh/origin': [
        ('m.nodeOrigin("https://ziran.run")', 'https://ziran.run'),
        ('m.nodeOrigin("http://ziran.run")', ''),
    ],
    'mesh/auth': [
        ('m.twoFactorCode("123456")', True),
        ('m.twoFactorCode("contains space")', False),
        ('m.normalizeTwoFactorCode("123 456")', '123456'),
    ],
    'mesh/authorization': [
        ('m.ownerAuthorizationRoute("/api/v1/authorization/requests")', True),
        ('m.ownerAuthorizationRoute("/api/v1/authorization/cancel")', True),
        ('m.ownerAuthorizationRoute("/api/v1/authorization/revoke")', True),
        ('m.ownerAuthorizationRoute("/api/v1/telegram/account/bind")', True),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/provider-1/intents")', True),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/a/intents")', True),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/abcdefghijklmnopqrstuvwxyz012345/intents")', True),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/abcdefghijklmnopqrstuvwxyz0123456/intents")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases//intents")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/Provider/intents")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/a_b/intents")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/%61/intents")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/a/intents?x=1")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/a/intents/")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/../intents")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/a/orders")', False),
        ('m.ownerAuthorizationRoute("https://example.org/api/v1/tokens/purchases/a/intents")', False),
        ('m.ownerAuthorizationRoute("/api/v1/tokens/purchases/é/intents")', False),
        ('m.identifier("sdk.notes", 1, 64)', True),
        ('m.identifier("bad space", 1, 64)', False),
        ('m.lowerHex("a0ff", 4)', True),
        ('m.lowerHex("A0FF", 4)', False),
        ('m.wholeJson("{}")', True),
        ('m.wholeJson("{} trailing")', False),
    ],

    'mesh/release': [
        ('m.versionValid("1.2.3")', True),
        ('m.versionValid("bad version")', False),
        ('m.compare("1.2.3", "1.2.4")', -1),
        ('m.compare("2.0.0", "1.9.9")', 1),
        ('m.sha256Matches("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")', True),
    ],
    'mesh/rewards': [
        ('m.rewardNameValid("daily")', True),
        ('m.rewardNameValid("bad/name")', False),
    ],

    'mesh/social': [
        ('m.normalizeFriendTarget(" @SDK_Notes ")', '@sdk_notes'),
        ('m.normalizeFriendTarget("SDK_Notes")', '@sdk_notes'),
    ],
    'mesh/events': [
        ('m.eventUrl("https://ziran.run")', 'wss://ziran.run/api/v1/sync/ws'),
        ('m.eventUrl("http://localhost:8080")', 'ws://localhost:8080/api/v1/sync/ws'),
    ],

    'mesh/storage': [
        ('settings = m.clearSessionSettings()', None),
        ('settings.sync_auth_token', ''),
        ('settings.sync_auth_token_expires_at', ''),
        ('settings.sync_auth_server_time', ''),
        ('settings.sync_auth_login_local_time', ''),
    ],
    'namespace/namespace': [
        ('m.namespaceRequest({"op": "write", "path": "/adapters-note.txt", "text": "ZX namespace"}).ok', True),
        ('m.namespaceRequest({"op": "write", "path": "/adapters-note.txt", "text": " verified", "append": True}).ok', True),
        ('m.namespaceRequest({"op": "read", "path": "/adapters-note.txt"}).text', 'ZX namespace verified'),
        ('m.namespaceRequest({"op": "remove", "path": "/adapters-note.txt"}).ok', True),
    ],
    'namespace/filesystem': [
        ('writer = m.filesystem({"action": "openWrite", "path": "/adapters-bytes.txt"})', None),
        ('writer.ok', True),
        ('m.filesystem({"action": "write", "handle": writer.handle, "bytes": [90, 88]}).ok', True),
        ('m.filesystem({"action": "finish", "handle": writer.handle}).ok', True),
        ('m.filesystem({"action": "text", "path": "/adapters-bytes.txt"}).text', 'ZX'),
        ('m.filesystem({"action": "unlink", "path": "/adapters-bytes.txt"}).ok', True),
    ],
    'namespace/operations': [
        ('create = m.startFileJob([{"action": "create", "path": "/adapters-job.txt"}])', None),
        ('made = m.stepFileJob(create, 32)', None),
        ('made.status', 'done'),
        ('made.completed', 1),
        ('remove = m.startFileJob([{"action": "delete", "path": "/adapters-job.txt"}])', None),
        ('removed = m.stepFileJob(remove, 32)', None),
        ('removed.status', 'done'),
        ('removed.failed', 0),
    ],
    'files/workspace': [
        ('workspace = m.workspace("sdk-adapters")', None),
        ('writer = workspace.create("bytes.txt", 1024)', None),
        ('writer.write([90, 88, 33])', None),
        ('writer.finish()', None),
        ('reader = workspace.open("bytes.txt", 1024)', None),
        ('reader.size()', 3),
        ('reader.read(1, 2)[0]', 88),
        ('reader.read(1, 2)[1]', 33),
        ('reader.close()', None),
        ('workspace.remove("bytes.txt")', None),
        ('workspace.close()', None),
    ],
}

# Entries without safe observable standalone cases are deliberately not passes.
UNEXERCISED = {
    'process/schedule': 'Android timer cancellation and overlapping callbacks are tested by tests/android/receiver-device/check.sh with handler.ts.',
}
for _key in ('process/async-hooks', 'process/timers-promises', 'process/fs-promises'):
    UNEXERCISED[_key] = 'Not authored: needs callback/await rendering to observe completion or context restoration.'
for _key in ('process/command', 'process/node', 'process/os'):
    UNEXERCISED[_key] = 'Not authored: needs a portable assertion for runner-specific process/environment/host identity.'
for _key in ('files/text', 'files/transfer', 'app/installed', 'clipboard/clipboard',
             'clipboard/timed', 'desktop/desktop', 'audio/recorder', 'camera/camera',
             'print/print', 'tray/tray'):
    UNEXERCISED[_key] = 'Not authored: needs a real host integration case without desktop interactions or capture.'
for _key in ('files/workspace', 'storage/accounts', 'storage/client', 'storage/documents',
             'namespace/namespace', 'namespace/filesystem', 'namespace/operations',
             'assets/assets', 'audio/audio', 'tasks/tasks', 'private-storage/scope', 'sqlite/sqlite'):
    UNEXERCISED[_key] = 'Not authored: needs isolated real host resource/provider setup without fabricated replies or owner data.'
for _entry in ('account', 'account-http', 'account-request', 'backup', 'backup-operation',
               'backup-online', 'blob', 'client-id', 'device', 'envelope', 'events',
               'http', 'keys', 'login', 'oqs', 'record', 'records', 'records-http',
               'recovery', 'rewards-http', 'seed', 'session', 'social', 'social-http',
               'storage', 'sync', 'sync-http'):
    UNEXERCISED['mesh/' + _entry] = 'Not authored: needs an explicit standalone data/protocol/key example; no credential access or network calls.'
for _key in ('http/text', 'server/server'):
    UNEXERCISED[_key] = 'Not authored: needs bounded local transport lifecycle setup without external calls.'

# Public deterministic byte vectors; expected HKDF/SHA-256 values use
# independent RFC 5869 / SHA-256 calculations, never private key material.
CASES.update({
 'mesh/events': [('m.eventUrl("https://ziran.run")', 'wss://ziran.run/api/v1/sync/ws'),
                 ('event = m.parseRemoteEvent(\'{"type": "sync_changed", "user_id_hash": '
                  '"00c890ef20309f03a932e6120d5a8d2a1508adbf9a39a8c00629b16a9415f07f", '
                  '"server_version": 7}\', '
                  "'00c890ef20309f03a932e6120d5a8d2a1508adbf9a39a8c00629b16a9415f07f')",
                  None),
                 ('event.kind', 'changed'),
                 ('event.serverVersion', 7)],

 'mesh/session': [('m.acceptLogin(401, "{}", 100).state', 'error'),
                  ('m.acceptLogin(401, "{}", 100).code', 7),
                  ('m.acceptLogin(200, "{}", 100).code', 3)],
 'mesh/sync': [('cursor = m.parseRecordCursor(\'{"version": 7, "collection": "notes", "id": '
                '"one"}\')',
                None),
               ('cursor.version', 7),
               ('cursor.collection', 'notes'),
               ('m.cursorAfter(cursor, cursor)', False)],
 'rpc/reply': [('m.reply(\'{"status": "ok", "data": 42}\').data', 42),
               ('m.reply("not json").status', 'failed'),
               ('m.revisionReply(\'{"status": "ok", "data": {"revision": "r2"}}\').revision',
                'r2')]})

for _key in CASES:
    UNEXERCISED.pop(_key, None)
