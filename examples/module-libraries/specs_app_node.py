"""Node client validation and unavailable-provider behavior through shared C99.

Reuse modules/app/node.c and node-core.c (BSD-3-Clause), not a frontend protocol.
The existing generic cell.close callback marks invocation and returns undefined;
it supplies no provider reply and contacts no installed app or remote node.
"""

CASES = {
    'app/node': [
        ('m.nodeContract', 'org.ziranlang.app.node'),
        ('m.nodePageLimit', 256),
        ('transport = cell("not called")', None),
        ('app = {"id": "documents", "api": 1}', None),
        ('scope = {"owner": "owner-😀", "node": "local-é"}', None),
        ('client = m.createNodeClient(transport.close, app, scope)', None),
        ('invalid_zero = client.list({"trashed": False, "limit": 0})', None),
        ('invalid_zero.status', 'error'),
        ('invalid_zero.error.code', 'invalid'),
        ('invalid_negative = client.list({"trashed": False, "limit": -1})', None),
        ('invalid_negative.status', 'error'),
        ('invalid_negative.error.code', 'invalid'),
        ('invalid_fraction = client.list({"trashed": False, "limit": 1.5})', None),
        ('invalid_fraction.status', 'error'),
        ('invalid_fraction.error.code', 'invalid'),
        ('invalid_large = client.list({"trashed": False, "limit": 257})', None),
        ('invalid_large.status', 'error'),
        ('invalid_large.error.code', 'invalid'),
        ('transport.read()', 'not called'),
        ('revision = client.revision()', None),
        ('revision.status', 'error'),
        ('revision.error.code', 'unavailable'),
        ('transport.read()', False),
        ('first_page = client.list({"trashed": False, "limit": 1})', None),
        ('first_page.status', 'error'),
        ('first_page.error.code', 'unavailable'),
        ('maximum_page = client.list({"trashed": True, "limit": 256})', None),
        ('maximum_page.status', 'error'),
        ('maximum_page.error.code', 'unavailable'),
        ('transport.write("pick not called")', None),
        ('pick = client.pick()', None),
        ('picked = pick.poll()', None),
        ('picked.state', 'error'),
        ('picked.error.code', 'unavailable'),
        ('transport.read()', False),
        ('transport.write("terminal pick cached")', None),
        ('again = pick.poll()', None),
        ('again.state', 'error'),
        ('again.error.code', 'unavailable'),
        ('transport.read()', 'terminal pick cached'),
        ('trashed = client.trash("document/😀?a=1#b", "revision/é😀")', None),
        ('trashed.status', 'error'),
        ('trashed.error.code', 'unavailable'),
        ('restored = client.restore("document/😀?a=1#b", "revision/é😀")', None),
        ('restored.status', 'error'),
        ('restored.error.code', 'unavailable'),
        ('transport.write("invalid identity not called")', None),
        ('invalid_client = m.createNodeClient(transport.close, {"id": "documents", "api": 0}, scope)', None),
        ('invalid_revision = invalid_client.revision()', None),
        ('invalid_revision.status', 'error'),
        ('invalid_revision.error.code', 'invalid'),
        ('transport.read()', 'invalid identity not called'),
    ],
}

FIXTURES = {
    'app/node': [
        'examples/module-libraries/state.c',
        'modules/app/node-core.c',
        'modules/app/client.c',
        'modules/rpc/reply.c',
    ],
}

UNEXERCISED = {
    'app/node': 'Validation and explicitly unavailable transport only. Successful provider revisions, snapshot cursors, trash/restore receipts, picker selection/cancellation and real installed-provider integration remain unexercised.',
}
