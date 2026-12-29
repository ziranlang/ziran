"""Worked examples and behavioral notes for the public core entry points."""

# The example source is the runnable file itself. Verify its stdout with --check-examples.
EXAMPLES = {
    'ocr': ('ocr', 'Reject an invalid image before recognition', 'Camera image handles must identify a live grayscale image provider. An invalid handle returns error/image before starting an engine. The Linux functional fixture separately exercises actual Tesseract recognition, ISO date regions and original pen geometry at 0, 90 and 270 degrees. Android uses the same C99 registration/trace core; printed task text and perspective correction remain outside the measured scope.', 'error\nimage'),
    'app': ('links', 'Exchange provider-owned links', 'Create a validated edit request using the stable v1 wire contract. Providers own their rows and opaque revisions. Missing or invalid operations remain unavailable. Legacy Habits identifiers are ABI names, not an application dependency.', 'true\n{"base":"r1","id":"edit","session_id":"row","deleted":false,"rounds":[7]}'),
    'asm': ('asm', 'Assemble a function that returns 42', 'The default syntax is GNU AT&T. Read the machine number 62 from the ELF header and the immediate 42 from the first instruction. Linking the object makes the global function available to callers.', '62\n42'),
    'bytes': ('hex', 'Decode bytes and explicit-endian Unicode', 'Hex decoding restores byte 128. The UTF-16 decoder reads little-endian bytes, including an astral surrogate pair. Check ok before using text; an incomplete pair returns a byte-span error.', '000f80ff\n128\nAé😀\ntruncated'),
    'color': ('rgb', 'Build a CSS accent color', 'Pass red, green and blue channels in that order. Each channel occupies two digits of the returned hex color.', '#ff0080'),
    'cpp': ('assembly', 'Select an assembly directive', 'Define WIDTH and test its value before expanding the active line. The result keeps its final newline.', '.byte 8\n'),
    'crypto': ('sha256', 'Hash a short message', 'Hash the three letters abc and compare the complete hexadecimal digest. Use digestSha256 for a byte array.', 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad'),
    'csv': ('csv', 'Change the delimiter without splitting a city name', 'The parser keeps the quoted comma inside one field. Formatting the rows with a pipe leaves that comma intact.', 'Lima, Peru\ncity|region\nLima, Peru|PE'),
    'elf': ('elf', 'Package a function that returns 42', 'Encode a move into EAX followed by a return. The object identifies x86-64 with machine number 62. The first instruction carries the immediate value 42.', '62\n42'),
    'formula': ('reference', 'Move a spreadsheet formula', 'Copy the formula two rows down and one column right. The tax rate stays in B2. Inserting a row above the sheet then moves both references, including the fixed rate.', '=B4*$B$3'),
    'gltf': ('gltf', 'Count nodes in a glTF document', 'Encode the JSON as UTF-8 bytes before inspecting it. Check ok before reading the node count or the error message.', '1'),
    'http': ('text', 'Fetch the core directory over HTTPS', 'This command needs internet access. It polls every 10 milliseconds until the transfer ends, then prints the HTTP status. In a UI, poll once per frame to keep the interface responsive.', '200'),
    'i18n': ('i18n', 'Switch languages with one translation key', 'Each catalog holds one key and value per line, separated by a pipe. The language index selects the catalog at call time.', 'Hello\nHola'),
    'json': (
        'reader', 'Read settings and preserve an exact numeric identifier',
        'The first update stops at the comma at offset 10. Check ok and the value type before merging the corrected JSON. '
        'The new font size keeps the saved theme. A number callback retains the identifier as its original text, before double rounding.',
        'trailing-object-comma 10\ndark 16\n123456789012345678901'
    ),
    'math': ('range', 'Read every other sample in reverse',
             'Start at the last of six samples and step back two at a time. The plan selects indices 5, 3 and 1. Its count lets you visit only those samples without reversing the array.', '60\n40\n20'),
    'namespace': ('namespace', 'Read the current virtual directory', 'This example only reads the current directory. The command sets the SDK directory as the namespace root. The path is relative to the virtual filesystem, so its root appears as a single slash.', '/'),
    'qr': ('encode', 'Size a QR code before drawing it', 'Use medium error correction. The result contains a square 21 modules wide and 441 cells. Check ok before reading the grid.', '21\n441'),
    'records': ('order', 'Sort labels without rearranging the original data', 'The two alpha labels retain their original order at indices 1 and 2. The first item in the input remains beta.', '1\n2\nbeta'),
    'rpc': ('reply', 'Read a revision and handle malformed input', 'Check the reply status before using its revision. The second call shows the status returned for invalid JSON.', 'r2\nfailed'),
    'statistics': ('samples', 'Maintain a three-sample moving average', 'Appending 9 evicts the oldest reading. The remaining values are 2, 3 and 9. Their mean rounds to 467 hundredths, or 4.67.', '2\n467'),
    'spreadsheet': ('workbook', 'Calculate a small sheet', 'Cells take the text a person would type, formulas included. Evaluate the document once, then read the calculated number, what the cell shows and the first sheet as CSV. A broken formula gives an error record, such as { error: "#DIV/0!" }, instead of a number.', '42\n42\n41,42'),
    'ip': ('ip', 'Normalize an IPv6 address and check a subnet', 'Compress the longest run of zero fields. Then clear host bits in an IPv4 prefix and check a second address against that network.', '2001:db8::1\n192.0.2.128/25'),
    'tcpip': ('tcpip', 'Send a binary IPv6 datagram', 'Bind a local port, send three bytes to that port and poll the loopback queue. The received hex preserves zero and 255.', '00ff41'),
    'text': ('markdown_format', 'Parse Markdown into a reusable document', 'Read the heading node, then render the same document as HTML. Marked and the Markdown editor both use this parser through their own APIs.', 'heading\n<h1>Notes</h1>\n<p>Hello <strong>world</strong>.</p>'),
    'time': ('calendar', 'Step across a leap day', 'Convert the calendar date to an ordinal before adding days. Converting back includes February 29 and then advances to March 1.', '20240229\n20240301'),
    'ui': ('markdown', 'Build a grid and render a Markdown document', 'Five choices form three rows. The Markdown view parses a Unicode heading and a relative guide link into ordinary ZX elements; the application supplies navigation and image resolution for its document location.', '3\n5\nh1\n./guide.md'),
    'zip': ('zlib', 'Round-trip a bounded binary payload', 'Compress four bytes, then cap decompression at four bytes. The restored length and second byte show that the binary payload survived.', '4\n255'),
}

# One note per manifest entry. The generator reads value signatures and types from the SDK.
NOTES = {
    'ocr/ocr': 'Recognize a live grayscale image with a real host engine, poll word bounds, then extract ISO dated blocks and original bounded M/L geometry. Rotation is shared between recognition and tracing. No inferred dates, image-embedded paths or replacement handwriting fonts. Arbitrary printed task text remains without original template metadata.',
    'app/installed': 'Discover verified app identities by exact contract and invoke or poll their current installation. Providers enforce data scope. Missing installations return unavailable.',
    'app/node': 'Create an installed-provider client for an explicit owner/node scope. Read revisions, list bounded snapshots, trash or restore opaque IDs with an expected revision, and poll foreground picks. Invalid requests and unavailable providers return named errors.',
    'app/protocol': 'Dispatch lifecycle identification, frame, command, save and back requests. Identification does not open the app or prepare rendering.',
    'app/links': 'Neutral provider registry, scoped service, receipt replay/polling and exact legacy v1 link wire. Numeric source policy belongs to callers. Target views must be explicit for generic session edits; unknown views fail closed.',
    'asm/asm': 'assemble accepts preprocessed GNU x86-64 source and returns the complete ELF64 relocatable object as bytes. Use .intel_syntax noprefix for Intel operands and .code16, .code32 or .code64 for instruction defaults. Supported forms include x87 and masked AVX-512 instructions. Unsupported instructions, malformed directives and unresolved local labels throw. Use ziran/cpp to preprocess conditional source.',
    'bytes/array': 'Check that every item is an integer from 0 through 255. An empty array is valid.',
    'bytes/base64url': 'Encode unpadded URL-safe Base64. Decoding requires canonical input within the supplied byte limit and returns undefined on failure.',
    'bytes/buffer': 'Create, allocate or concatenate byte buffers. Read integers in big-endian order and convert text with the listed encodings.',
    'bytes/encoding': 'TextEncoder and TextDecoder handle UTF-8; flush streamed input with an empty decode call. decodeUtf16 and decodeUtf32 take integer bytes and an explicit littleEndian flag. Check ok, then read text or the neutral code, offset and length in bytes. They preserve a leading BOM and reject malformed input without replacement or streaming.',
    'bytes/hex': 'Encode as lowercase hex or accept either case on input. Decoding an odd number of digits or a non-hex character returns undefined. The length check counts digits.',
    'color/rgb': 'Convert three channel values from 0 through 255 to a six-digit color string with a leading #.',
    'crypto/blake2b': 'Compute a BLAKE2b digest with a requested size in bytes. Supply a key for keyed hashing.',
    'crypto/chacha20': 'Generate a block, transform a byte array with a block counter, or derive an HChaCha20 subkey. The stream transform alone does not authenticate messages.',
    'crypto/chacha20-poly1305': 'Seal a message with a unique nonce per key. The final 16 bytes are the authentication tag. Opening requires matching associated data.',
    'crypto/hkdf': 'Derive the requested number of bytes from input key material, salt and context using HKDF-SHA256.',
    'crypto/hmac': 'Pass key bytes first and message bytes second to compute a keyed message digest.',
    'crypto/node': 'Create a hash, feed it successive chunks with update and finish with digest. The same entry provides random bytes and UUIDs.',
    'crypto/openssl': 'Decrypt an OpenSSL-format message with its passphrase and iteration count. Check for undefined before using the plaintext.',
    'crypto/pbkdf2': 'Start a password derivation job and keep the returned ID. Poll until done or cancel a job you no longer need. Only the done state carries derived bytes.',
    'crypto/poly1305': 'Authenticate a message with a one-time key. Use a fresh key for each message.',
    'crypto/sha1': 'Compute the SHA-1 digest of input bytes for compatibility with existing formats.',
    'crypto/sha256': 'Hash text to a hexadecimal string or hash bytes to a 32-byte digest. Check the byte result before indexing it.',
    'crypto/sha512': 'Hash input bytes to a 64-byte SHA-512 digest. Check for undefined before reading it.',
    'crypto/stream': 'Create an independent SHA-256 stream, update it with integer bytes from 0 through 255, then finish once to obtain 32 digest bytes. Updates copy input bytes; empty chunks are valid. Finish retires the stream. Close cancels unfinished work and is idempotent; updates or finishes after retirement throw.',
    'crypto/xchacha20-poly1305': 'Use a fresh 24-byte nonce for each message. The sealed output includes the 16-byte tag. Check the open result before using the plaintext.',
    'cpp/assembly': 'Preprocess standalone assembly text with __ASSEMBLER__ defined. Invalid conditionals, active #error directives and file includes throw. For nested files and target definitions use zcpp_preprocess_file in cpp.h.',
    'csv/csv': 'Parse delimited text into rows, including quoted delimiters, line breaks and doubled quotes. Formatting joins rows with LF. Select parseRfc4180 and formatRfc4180 for the explicit ASCII grammar, equal record widths and CRLF output; invalid profile input throws.',
    'elf/elf': 'writeFunction accepts a symbol name and an array of x86-64 instruction bytes. It returns a relocatable object with one global function and a non-executable stack note. Empty inputs, NUL in the name and invalid bytes throw. Use ziran_elf_write in C99 for multiple sections, COMDAT groups and explicit relocation addends.',
    'formula/calculate': 'Evaluate a spreadsheet formula with a callback that resolves cell references. Check the result type before using its value.',
    'formula/integer': 'Evaluate a bounded integer expression with named values. Check ok before using the numeric result.',
    'formula/number': 'Format a spreadsheet cell number with fifteen significant digits.',
    'formula/reference': 'Find references by UTF-16 offset with zero-based coordinates. relocate respects dollar signs during copy. shiftReferences takes a zero-based start and signed count to insert or remove rows or columns. local includes unqualified cells. rewriteSheet renames a sheet or removes references when the new name is null. Deleted and out-of-bounds references become #REF!.',
    'gltf/gltf': 'Inspect glTF 2.0 or VRM bytes for scene and resource counts. On success, vrm.version is −1 for plain glTF. On failure, read error.',
    'http/mime': (
        'Create an initially empty MIME database, then add media types, encodings and suffix aliases or read a mime.types text. '
        'Resolve a path to separate type and encoding values; either can be null when no mapping exists. '
        'Aliases can chain and media types match extensions without case, while encoding suffixes are case-sensitive. '
        'Use extensions to list the registered suffixes for a media type. Each database keeps its own mappings.'
    ),
    'http/text': (
        'Set timeout in milliseconds and maxBytes in bytes. Call start, then poll the returned ID until done or error. '
        'Check status even on done, since an HTTP 404 completes the transfer. Call cancel to release an outstanding ID. '
        'For binary GETs, call startBytes, wait for pollBytes to report the length, then call readBytes until last is true. '
        'Use executeBinary to send integer bytes from 0 to 255 and receive status, headers and raw bytes in one call. '
        'GET and HEAD require an empty body. On Linux this call blocks the calling thread. In Chromium, the program pauses '
        'while Fetch runs and resumes once, leaving the browser event loop free. Android device behavior remains unverified.'
    ),
    'i18n/i18n': 'Build a translation function from ordered catalogs. The function reads the array on each call, so replacing a catalog updates later translations.',
    'i18n/languages': 'Use matching indices to pair language codes with names and writing directions. Query systemLanguage for the host selection.',
    'json/diagnostics': (
        'Call validate(text) to check a JSON string without building a value. If ok is true, code is “ok” and '
        'offset is the length of the input. Otherwise code identifies the syntax error and offset gives its '
        'zero-based position in UTF-16 code units. For example, “colon” marks a missing colon after a key. '
        'The scanner reports “depth” when more than 512 nonempty arrays or objects are nested. '
        'Passing a non-string throws an error.'
    ),
    'json/json': 'Test an unknown value before copying or merging object fields. Fields absent from a patch remain in the merged object.',
    'json/members': 'Read ordered object members while preserving duplicate names and original value text. Invalid objects return undefined.',
    'json/patch': 'Apply a JSON Merge Patch. A null member removes a field, nested objects merge recursively and arrays replace their previous value.',
    'json/reader': (
        'Read text into values and check ok before using value. Grammar failures return code and a UTF-16 offset; non-string input throws. '
        'Defaults accept strict JSON, use double numbers and keep the last duplicate object field. '
        'onNumber receives the original spelling and an integer-grammar flag. onObject receives ordered [name, value] pairs, including duplicates. '
        'Callbacks replace those values, run before any later syntax failure and propagate thrown values. '
        'allowControls admits raw string controls; literals adds exact spellings converted by onLiteral, or returned as text. '
        'The bounded stack permits 512 pending nonempty containers. These options do not relax validate or objectMembers.'
    ),
    'math/math': 'Work with integers, bounds and ratios. isqrt floors the root and returns zero for negative inputs. div_ceil returns zero for a zero divisor. lerp uses a percentage from 0 to 100.',
    'math/range': (
        'Call plan(length, step, start?, stop?) with safe integers. Omit a bound or pass null to use the end in that direction. '
        'The stop is exclusive. Negative bounds count from the end, so an explicit stop of −1 names the last element. '
        'Bounds are clipped. A negative length, zero step or invalid number gives ok = false. '
        'On success, use first + i × step for i from zero up to count − 1. An empty range has count zero.'
    ),
    'namespace/namespace': 'Send a tagged operation to the virtual filesystem. Paths resolve inside the configured namespace. Check ok before reading cwd, entries or text.',
    'namespace/directory': 'Open a directory and tick it to advance loading or watch events. Refresh after changes and close the directory when finished.',
    'namespace/operations': 'Start a file job, step it incrementally and inspect the per-path outcomes. Use the job controls for cancellation or reversal.',
    'namespace/filesystem': 'Dispatch filesystem actions by name. Keep returned handles for subsequent reads or writes and close them when finished.',
    'qr/qr': 'Read QR data from PNG or JPEG, or read a UTF-8 text file. Supply a byte limit to decodeFile. The file read opens no dialog.',
    'qr/encode': 'Encode text with an optional error-correction level. A successful result gives the side length and a flat array of cells.',
    'qr/frame': 'Decode a live image handle. Multiple symbols are joined with newlines. The caller retains ownership of the image.',
    'records/order': 'Get a stable lexicographic ordering as zero-based indices. Apply the same indices to parallel arrays without modifying the keys.',
    'records/keymap': 'Store ordered keys using caller-supplied integer hashing and equality. Replacement retains the original key, copy retains insertion hashes, and lookup distinguishes an absent key from a null value. The runnable examples/core/keymap.ts changes a stored key and prints 31, changed and 1.',
    'records/records': 'Read and update day-count records and comma-separated numeric metadata. Keep the updated string returned by each setter.',
    'rpc/reply': 'Decode a JSON reply and check status before using data. Use revisionReply to extract a revision. Malformed input reports failed.',
    'statistics/samples': 'Append a reading in place with a fixed history limit. Average values in integer hundredths or find the longest empty arc in a periodic series.',
    'spreadsheet/workbook': 'Create an empty workbook or open .gnumeric, .xlsx, .ods and CSV bytes with a name. setCell takes the text a person types, evaluate recalculates, and cellValue gives the number, text, logical or an error record. editStructure moves formulas with rows and columns, snapshot and restore undo any change, copyRange and pasteRange copy cells with their looks, chart returns a chart as data, and fileBytes saves .gnumeric, .ods or CSV. Documents hold up to 16,777,216 rows, 16,384 columns and 16,777,216 cells; fileBytes returns null for another name.',
    'text/pattern': 'Match byte arrays with the bounded Lua-grammar pattern engine. matchAt returns span offsets, captures and explicit status. Lua naming, indexing and replacement callbacks remain in its adapter.',
    'text/standards': 'Unicode 17 normalization, case folding, segmentation and bidirectional ordering. Mode 4 folds Straße to strasse. Mode 1 composes A and the ring into Å. The grapheme boundary follows both input scalars. Hebrew reads right to left.',
    'text/casing': 'Unicode 15.1 full lowercase and uppercase on UTF-16 text. Mode 0 selects default casing, 1 Turkic and 2 Lithuanian. Context uses the original input; expansions, supplementary characters and isolated surrogates are preserved. Locale names and argument coercion belong to callers.',
    'text/ascii': 'Trim text, compare strings ignoring ASCII case or parse an integer.',
    'text/concat': 'Join a sequence of strings in order. Include any separators in the parts array.',
    'text/fit': 'Match candidate sizes to measured heights and choose a fit under the supplied maximum height.',
    'text/format': 'Fill one or two %d placeholders with numbers in argument order.',
    'text/html_format': 'Parse an HTML fragment into neutral element and text nodes with attributes and children. The HTML tokenizer decodes character references. Parsing is inert; the caller chooses which elements, attributes and URLs to render or execute.',
    'ip/wire': 'Build single DNS, mDNS, DoH, NTP, STUN, TURN, MQTT, SSH, SFTP and mail messages. Wire.answer decodes an indexed A, AAAA, PTR or CNAME answer. Connections and authentication belong to the caller.',
    'ip/ip': 'Ip.address and Ip.network return canonical text or null for invalid literals. Ip.contains rejects malformed input and differing IP families. No DNS lookup is performed.',
    'tcpip/tcpip': 'Start lwIP with local IPv4 and IPv6 addresses. Bind UDP or listen and connect with TCP. Poll elapsed milliseconds and exchange raw packets through inputPacket and outputPacket. Negative status means failure. Receive returns hex, an empty string while idle or error for a closed or invalid stream.',
    'text/markdown_format': 'Parse a document or inline text into neutral nodes with kind, source text, attributes and children. renderHtml consumes the document. Select gfm explicitly for tables, task lists and strikethrough. See the data formats guide for the relationship to Marked compatibility.',
    'text/markdown': 'Produce display or editable lines. For incremental processing, pass the cursor to the next step.',
    'text/utf8': 'byteLength counts the bytes written by encodeUtf8. For example, café takes five bytes and four display cells. Lua strings are read as UTF-8. decodeUtf8 returns undefined for malformed sequences or invalid byte values. Set ambiguousWide to count ambiguous characters as two cells.',
    'time/calendar': 'Convert between Gregorian YYYYMMDD integers and day ordinals. Use ordinals for arithmetic and lastDayOfMonth for calendar boundaries.',
    'time/civil': 'Convert Gregorian dates to Julian and Buddhist dates, add days or months, look up an ISO week date, find recurring dates and measure interval overlap. Adding a month clamps the day to the end of the month. Recurrences skip dates that do not exist.',
    'time/clock': 'Read safe integer milliseconds from the host monotonic clock for local elapsed times and deadlines. Its origin is unspecified and cannot be persisted as civil time. Failure to read the clock throws. The time entry reexports this same operation.',
    'time/duration': 'Format elapsed seconds as whole hours or minutes with a two-digit remainder.',
    'time/instants': 'Count Gregorian days from 1970-01-01 and convert Unix seconds to year, month, day and weekday. Sunday is zero. Read and parse TZif files to look up zone offsets.',
    'time/month': 'Offset a month across year boundaries and build a calendar grid with a chosen first weekday.',
    'time/picker': 'Clamp, select and step through time-picker values. A value of −1 means no time has been chosen.',
    'time/recurrence': 'Expand a bounded iCalendar rule into date or date-time occurrences with interval, count and selection filters.',
    'time/rfc3339': 'Parse Unix milliseconds or normalize RFC 3339 and annotated timestamps to UTC while preserving fractional digits and leap seconds.',
    'time/sky': 'Estimate the geocentric longitude of the Sun and Moon in degrees and the lunar phase in turns for a Gregorian YYYYMMDD date and UTC hour. These are calendar estimates only.',
    'time/time': 'Convert between local dates, seconds and clock minutes. Persisted minutes range from 1 to 1440. Zero represents unknown time.',
    'time/utc': 'Read ISO calendar, ordinal and week dates. Convert between UTC strings and Unix milliseconds. Formatted output includes milliseconds when they are nonzero.',
    'ui/animation': 'Feed frame timestamps to the animation clock and read elapsed time from the returned object.',
    'ui/composition': 'Keep state across renders with remember. Read it in the active group, write it from an event handler and dispose the root when the view closes.',
    'ui/dialog': 'Compose a dialog with a body and a separate action area. Pass child elements through the component props.',
    'ui/drag': 'Track a drag through pointer events. Connect the gesture callbacks to the draggable element.',
    'ui/press': 'Handle taps, holds and cancellation. Wire the click handler as well as pointer events for keyboard activation.',
    'ui/grid': 'Group numbered choices into rows using a positive column count. The last row may contain fewer items.',
    'ui/markdown': 'Render full CommonMark/GFM source or a parsed document as ordinary ZX elements. Resolve README-relative links and supply real image handles for dynamic native images. Raw HTML uses the fragment parser and inert document policy. The editor line view remains available.',
    'ui/popover': 'Position content relative to an anchor and handle dismissal through the popover props.',
    'ui/scroll-motion': 'Advance scroll position through drag, release and frame updates. Use scrollTo for a target position.',
    'ui/text-fit': 'Provide live text and size constraints. Mount the returned measurements element, then read the computed layout and style.',
    'ui/text-width': 'Mount the measurements element and read width after layout. The text callback supplies the current content.',
    'ui/time-picker-state': 'Create the interaction state for a time picker and coordinate the selected value with its controls.',
    'ui/time-picker': 'Render a time picker using the supplied selection and interaction state.',
    'ui/tooltip': 'Attach a tooltip to its target and supply the content through the component properties.',
    'ui/virtual-list': 'Calculate the visible row window or render a virtual list. Memoized rows need a stable item identity and a snapshot of all rendering inputs.',
    'ui/rich-editor': 'Create editor state, issue editing commands and inspect undo and redo availability before updating the controls.',
    'zip/zlib': 'Compress and decompress gzip data synchronously or with callbacks. Set maxOutputLength to bound the decompressed result.',
    'zip/zip': 'Open an archive in private storage or append chunks to a buffer of known size. Finish the buffer, check the archive and close it after reading.',
}

# Group modules on /core by domain for quick filtering.
CATEGORIES = {
    'asm': 'Assembly',
    'cpp': 'Assembly',
    'elf': 'Assembly',
    'bytes': 'Encoding & crypto',
    'crypto': 'Encoding & crypto',
    'zip': 'Encoding & crypto',
    'csv': 'Data formats',
    'formula': 'Data formats',
    'gltf': 'Data formats',
    'json': 'Data formats',
    'records': 'Data formats',
    'spreadsheet': 'Data formats',
    'math': 'Math & time',
    'statistics': 'Math & time',
    'time': 'Math & time',
    'color': 'Text & UI',
    'i18n': 'Text & UI',
    'ip': 'Network & system',
    'tcpip': 'Network & system',
    'text': 'Text & UI',
    'ui': 'Text & UI',
    'ocr': 'Vision & codes',
    'qr': 'Vision & codes',
    'app': 'Network & system',
    'http': 'Network & system',
    'namespace': 'Network & system',
    'rpc': 'Network & system',
}

# Python examples that call the core through a Python compatibility module.
PYTHON_ADAPTERS = {
    'bytes': 'binascii + bytes/encoding',
    'color': 'colorsys',
    'crypto': 'hashlib',
    'csv': 'csv',
    'http': 'requests',
    'json': 'json + json/reader',
    'math': 'numpy',
    'statistics': 'statistics',
    'time': 'datetime',
    'zip': 'gzip',
}
