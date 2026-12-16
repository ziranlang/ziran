"""Portable document, CLI and host-service examples."""
CASES = {
    'gnumeric/document': [
        ('services = fixture("document-inputs.ts", "calculations")', None),
        ('book = m.createDocument([], services)', None),
        ('book.sheetCount()', 1),
        ('book.setCell(0, 0, 0, "21")', True),
        ('book.setCell(0, 0, 1, "=A1*2")', True),
        ('book.evaluate()', None),
        ('book.cellText(0, 0, 1)', '=A1*2'),
        ('book.cellDisplay(0, 0, 1)', '42'),
        ('book.setCell(0, 0, 0, "5")', True),
        ('book.evaluateChanged()', None),
        ('book.cellDisplay(0, 0, 1)', '10'),
        ('book.free()', None),
    ],
    'print/print': [
        ('inputs = fixture("print-inputs.ts", "printInputs")', None),
        ('page = m.previewBookSide(inputs.pages, inputs.font, inputs.layout)', None),
        ('page.mime', 'image/png'),
        ('is_undefined(page["__ziranResource"])', False),
        ('is_undefined(m.previewBookSide([], inputs.font, inputs.layout))', True),
    ],
    'kanban/cli': [
        ('board = fixture("scratch-inputs.ts", "scratch", "cli-board")', None),
        ('m.run(board, ["kanban", "help"]).status', 0),
        ('m.run(board, ["kanban", "add", "Write examples"]).status', 0),
        ('listing = m.run(board, ["kanban", "list", "--json"])', None),
        ('listing.status', 0),
        ('equal(listing.output, "")', False),
        ('m.run(board, ["kanban", "done", "write-examples"]).status', 0),
        ('m.run(board, ["kanban", "unknown"]).status', 2),
    ],
    # The standalone runner has no task embedding or authority to launch child images.
    'tasks/tasks': [
        ('tasks = m.list()', None),
        ('tasks.ok', False),
        ('tasks.error', 'unavailable'),
        ('m.wait(0).error', 'unavailable'),
    ],
    'websocket/websocket': [
        ('url = fixture("websocket-inputs.ts", "address")', None),
        ('connection = m.connect({"url": url})', None),
        ('connection.state', 'started'),
        ('opened = fixture("websocket-inputs.ts", "nextEvent", m.poll, connection.id)', None),
        ('opened.state', 'open'),
        ('m.send(connection.id, "Hello, ZX").state', 'sent'),
        ('echo = fixture("websocket-inputs.ts", "nextEvent", m.poll, connection.id)', None),
        ('echo.messages[0].text', 'Hello, ZX'),
        ('m.send(connection.id, [0, 127, 128, 255]).state', 'sent'),
        ('binary = fixture("websocket-inputs.ts", "nextEvent", m.poll, connection.id)', None),
        ('binary.messages[0].bytes[0]', 0),
        ('binary.messages[0].bytes[3]', 255),
        ('m.close(connection.id, 1000).state', 'closed'),
    ],
}
FIXTURES = {
    'gnumeric/document': ['examples/module-libraries/document-inputs.ts'],
    'print/print': ['examples/module-libraries/print-inputs.ts', 'modules/paint/assets/LiberationMono-Regular.ttf', 'examples/account-forms/flower.png'],
    'kanban/cli': ['examples/module-libraries/scratch-inputs.ts'],
    'websocket/websocket': ['examples/module-libraries/websocket-inputs.ts', 'examples/module-libraries/websocket-peer.py'],
}

UNEXERCISED = {
    'tasks/tasks': 'Checks the documented unavailable result in the standalone runner. Spawning, waiting for and stopping a child image require an embedding that supplies the task service.',
    'print/print': 'Renders a PNG preview and rejects an empty layout. Does not submit a job to a physical printer.',
}
