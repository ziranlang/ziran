"""Observable crypto operations with reference vectors and ephemeral keys.

Fixed keys/nonces are test vectors. No persistent credentials are accessed.
Async jobs exercise start/cancel: the expression renderer has no polling loop.
"""
import hashlib
import hmac

CASES = {}


def vector(module, expression, expected, name='digest'):
    """Assert every result byte against an independent reference."""
    operations = CASES.setdefault(module, [])
    operations.append((name + ' = ' + expression, None))
    operations.append((f'length({name})', len(expected)))
    operations.extend((f'{name}[{i}]', byte) for i, byte in enumerate(expected))


ABC = [97, 98, 99]
KEY = list(range(32))
NONCE = list(range(12))
for algorithm in ('sha1', 'sha256', 'sha512'):
    vector('crypto/' + algorithm, f'm.digest{algorithm.title()}({ABC})',
           hashlib.new(algorithm, b'abc').digest())
CASES['crypto/sha256'].append(('m.sha256("abc")', hashlib.sha256(b'abc').hexdigest()))
CASES['crypto/stream'] = [('empty = m.createSha256()', None)]
vector('crypto/stream', 'empty.finish()', hashlib.sha256(b'').digest(), 'empty_digest')
CASES['crypto/stream'] += [
    ('empty.close()', None), ('empty.close()', None),
    ('first = m.createSha256()', None), ('second = m.createSha256()', None),
    ('input_bytes = [97, 98]', None), ('first.update(input_bytes)', None),
    ('input_bytes[0] = 0', None), ('input_bytes[1] = 0', None),
    ('second.update([0])', None), ('first.update([])', None),
    ('first.update([99])', None), ('second.update([255, 128])', None),
]
vector('crypto/stream', 'first.finish()', hashlib.sha256(b'abc').digest(), 'first_digest')
vector('crypto/stream', 'second.finish()', hashlib.sha256(bytes([0, 255, 128])).digest(), 'second_digest')
# Split a binary message immediately before and after the 64-byte block boundary.
STREAM_BYTES = list(range(128)) + [128, 255]
CASES['crypto/stream'] += [
    ('blocks = m.createSha256()', None),
    (f'blocks.update({STREAM_BYTES[:63]})', None),
    (f'blocks.update({STREAM_BYTES[63:65]})', None),
    ('blocks.update([])', None),
    (f'blocks.update({STREAM_BYTES[65:]})', None),
]
vector('crypto/stream', 'blocks.finish()', hashlib.sha256(bytes(STREAM_BYTES)).digest(), 'blocks_digest')
CASES['crypto/stream'] += [
    ('first.close()', None), ('second.close()', None), ('blocks.close()', None),
    ('cancelled = m.createSha256()', None), ('cancelled.update([42])', None),
    ('cancelled.close()', None), ('cancelled.close()', None),
]
vector('crypto/blake2b', f'm.blake2b({ABC}, 32)', hashlib.blake2b(b'abc', digest_size=32).digest())
vector('crypto/blake2b', f'm.blake2b({ABC}, 32, [107, 101, 121])',
       hashlib.blake2b(b'abc', key=b'key', digest_size=32).digest(), 'keyed')
for algorithm in ('sha1', 'sha256', 'sha512'):
    vector('crypto/hmac', f'm.hmac{algorithm.title()}([107, 101, 121], {ABC})',
           hmac.digest(b'key', b'abc', algorithm), algorithm)
# RFC 5869 test case 1.
vector('crypto/hkdf', f'm.hkdfSha256({[11] * 22}, {list(range(13))}, {list(range(240, 250))}, 42)',
       bytes.fromhex('3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865'))
# RFC 8439 section 2.3.2.
vector('crypto/chacha20', f'm.chacha20Block({KEY}, {[0,0,0,9,0,0,0,74,0,0,0,0]}, 1)',
       bytes.fromhex('10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c733c068030422aa9ac3d46c4ed2826446079faa0914c2d705d98b02a2b5129cd1de164eb9cbd083e8a2503c4e'))
CASES['crypto/chacha20'] += [
    (f'encrypted = m.chacha20({KEY}, {NONCE}, 7, {ABC})', None),
    (f'plain = m.chacha20({KEY}, {NONCE}, 7, encrypted)', None),
    ('plain[0]', 97), ('plain[1]', 98), ('plain[2]', 99),
]
# draft-irtf-cfrg-xchacha section 2.2.1.
vector('crypto/chacha20', f'm.hchacha20({KEY}, {[0,0,0,9,0,0,0,74,0,0,0,0,49,65,89,39]})',
       bytes.fromhex('82413b4227b27bfed30e42508a877d73a0f9e4d58a74a853c12ec41326d3ecdc'), 'subkey')
# RFC 8439 section 2.5.2.
vector('crypto/poly1305', f'm.poly1305({list(bytes.fromhex("85d6be7857556d337f4452fe42d506a80103808afb0db2fd4abff6af4149f51b"))}, {list(b"Cryptographic Forum Research Group")})',
       bytes.fromhex('a8061dc1305136c6c22b8baf0c0127a9'))
for entry, nonce in [('chacha20-poly1305', NONCE), ('xchacha20-poly1305', list(range(24)))]:
    CASES['crypto/' + entry] = [
        (f'sealed = m.seal({KEY}, {nonce}, {ABC}, [42])', None),
        ('length(sealed)', 19),
        (f'plain = m.open({KEY}, {nonce}, sealed, [42])', None),
        ('plain[0]', 97), ('plain[1]', 98), ('plain[2]', 99),
        (f'is_undefined(m.open({KEY}, {nonce}, sealed, [43]))', True),
        (f'is_undefined(m.open({[255] * 32}, {nonce}, sealed, [42]))', True),
        (f'is_undefined(m.seal([], {nonce}, {ABC}, [42]))', True),
    ]
CASES['crypto/node'] = [
    ('hash = m.createHash("sha256")', None), ('hash.update("a")', None),
    ('hash.update(raw([98, 99]))', None),
    ('hash.digest("hex")', hashlib.sha256(b'abc').hexdigest()),
    ('empty = m.createHash("sha512")', None),
    ('empty.digest("hex")', hashlib.sha512(b'').hexdigest()),
    ('length(m.randomBytes(16))', 16), ('length(m.randomUUID())', 36),
]
# OpenSSL AES-256-CBC, PBKDF2-HMAC-SHA512, ten iterations, salt 00..07.
CASES['crypto/openssl'] = [
    ('m.openSslDecrypt("U2FsdGVkX18AAQIDBAUGB9FivIU3+mkkMeyRSxHJPAYGIiUglLHmoJFWlxApaHw5", "example", 10)',
     'SDK crypto example'),
    ('is_undefined(m.openSslDecrypt("invalid", "example", 10))', True),
]
CASES['crypto/pbkdf2'] = [
    ('job = m.start([112, 119], [115, 97, 108, 116], 1, 32)', None),
    ('job.state', 'started'), ('m.cancel(job.id).state', 'cancelled'),
    ('m.poll(job.id).error', 'unknown'),
    ('m.start([], [], 0, 32).error', 'request'),
]
CASES['argon2id/derive'] = [
    ('job = m.start([112, 119], [0,1,2,3,4,5,6,7], {"memoryKiB": 32, "passes": 1, "lanes": 1, "length": 16})', None),
    ('job.state', 'started'), ('m.cancel(job.id).state', 'cancelled'),
    ('m.poll(job.id).error', 'unknown'),
    ('m.start([], [], {"memoryKiB": 0, "passes": 1, "lanes": 1, "length": 16}).error', 'request'),
]
CASES['argon2id/password'] = [
    # Public libsodium 1.0.18 PHC fixture, including an astral UTF-8 character.
    ('then_equal(m.verify([112,117,98,108,105,99,32,102,105,120,116,117,114,101,32,240,159,152,128], "$argon2id$v=19$m=64,t=2,p=1$AAECAwQFBgcICQoLDA0ODw$xWUM9I8daKPS8QkzzroLbTfUxpKxo2c6V3uUIfNJ0o0"), True)', None),
]
CASES['bytes/array'] = [
    ('m.validBytes([0, 127, 255])', True), ('m.validBytes([])', True),
    ('m.validBytes([256])', False), ('m.validBytes([-1])', False),
    ('m.validBytes([1.5])', False),
]
CASES['bytes/hex'] = [
    ('m.encodeHex([0, 15, 128, 255])', '000f80ff'),
    ('decoded = m.decodeHex("000F80FF")', None),
    ('m.encodeHex(decoded)', '000f80ff'),
    ('m.isHex("00ff", 4)', True), ('m.isHex("00fg", 4)', False),
    ('m.isHex("00ff", 3)', False),
    ('is_undefined(m.decodeHex("0g"))', True),
    ('is_undefined(m.decodeHex("f"))', True),
]
CASES['bytes/base64url'] = [
    ('m.encodeBase64Url([0, 255, 254])', 'AP_-'),
    ('decoded = m.decodeBase64Url("AP_-", 3)', None),
    ('m.encodeBase64Url(decoded)', 'AP_-'),
    ('m.encodeBase64Url([102])', 'Zg'),
    ('m.decodeBase64Url("Zg", 1)[0]', 102), ('m.encodeBase64Url([])', ''),
    ('is_undefined(m.decodeBase64Url("AP_-", 2))', True),
    ('is_undefined(m.decodeBase64Url("!", 3))', True),
]
CASES['bytes/buffer'] = [
    ('buf = m.Buffer.concat([raw([0, 255, 65, 66])], 4)', None),
    ('buf.toString("hex")', '00ff4142'), ('buf.readUInt32BE(0)', 16728386),
    ('m.Buffer.byteLength("é", "utf8")', 2), ('m.Buffer.isBuffer(buf)', True),
    ('m.Buffer.alloc(3).toString("hex")', '000000'),
    ('m.Buffer.concat([buf, raw([67])], 5).toString("hex")', '00ff414243'),
]
FIXTURES = {'bytes/encoding': ['modules/bytes/base64.h', 'modules/bytes/ziran_bytes.h']}
CASES['bytes/encoding'] = [
    ('encoder = construct(m.TextEncoder)', None),
    ('encoder.encoding', 'utf-8'),
    ('encoded = encoder.encode("éA")', None),
    ('encoded[0]', 195), ('encoded[1]', 169), ('encoded[2]', 65),
    ('decoder = construct(m.TextDecoder, "utf-8", {"fatal": True})', None),
    ('decoder.decode(encoded, {"stream": False})', 'éA'),
    ('destination = raw([0, 0])', None),
    ('written = encoder.encodeInto("Aé", destination)', None),
    ('written.read', 1), ('written.written', 1),
    ('destination[0]', 65), ('destination[1]', 0),
    ('decoder.decode(raw([239, 187, 191, 65]), {"stream": False})', 'A'),
    ('decoder.decode(raw([195]), {"stream": True})', ''),
    ('decoder.decode(raw([169]), {"stream": False})', 'é'),
]

# CPython's strict codecs provide independent Unicode values and byte spans.
# Encoding selection and BOM removal are deliberately outside this core API.
def wide_case(expression, fields):
    name = 'wide' + str(len(CASES['bytes/encoding']))
    CASES['bytes/encoding'].append((name + ' = ' + expression, None))
    CASES['bytes/encoding'].extend((name + '.' + key, value) for key, value in fields.items())
    return name


for encoding, decoder_name, little in [
        ('utf-16-le', 'decodeUtf16', True), ('utf-16-be', 'decodeUtf16', False),
        ('utf-32-le', 'decodeUtf32', True), ('utf-32-be', 'decodeUtf32', False)]:
    for text in ['', 'Aé界😀', '\x00\x7f\u0080\u07ff\u0800\ud7ff\ue000\uffff\U00010000\U0010ffff', '\ufeffA']:
        data = list(text.encode(encoding))
        fields = dict(ok=True, code='ok', offset=len(data), length=0)
        if chr(0) not in text:
            fields['text'] = text
        name = wide_case(f'm.{decoder_name}(raw({data}), {little})', fields)
        if chr(0) in text:
            # Compare every UTF-8 byte, including NUL, without an invalid C
            # universal-character name or Lua Unicode escape in a literal.
            vector('bytes/encoding', f'encoder.encode({name}.text)', text.encode('utf-8'), name+'bytes')
    unit = 2 if '16' in encoding else 4
    order = 'little' if little else 'big'
    malformed = [b'A' * n for n in range(1, unit)]
    malformed += [code.to_bytes(unit, order) for code in [0xd800, 0xdc00]]
    if unit == 2:
        malformed += [b'\x00\xd8\x41\x00' if little else b'\xd8\x00\x00\x41']
        malformed += [(0xd800).to_bytes(2, order) + b'A']
    else:
        malformed += [code.to_bytes(4, order) for code in [0x110000, 0xffffffff]]
    for data in malformed:
        try:
            data.decode(encoding)
            raise AssertionError('invalid reference fixture')
        except UnicodeDecodeError as error:
            code = ('truncated' if 'truncated' in error.reason or 'unexpected end' in error.reason
                    else 'surrogate' if 'surrogate' in error.reason or unit == 2 else 'range')
            wide_case(f'm.{decoder_name}(raw({list(data)}), {little})',
                      dict(ok=False, text='', code=code, offset=error.start, length=error.end-error.start))
for invalid in [[-1], [256], [0.5], [65, 0, 999]]:
    wide_case(f'm.decodeUtf16({invalid}, True)',
              dict(ok=False, code='byte', offset=len(invalid)-1, length=1))
CASES['bytes/encoding'] += [
    ('m.encodeBase64([251, 255], False)', '+/8='),
    ('m.encodeBase64([251, 255], True)', '-_8'),
    ('m.encodeBase64([256], False) == None', True),
    ('strict = m.decodeBase64("+/8=", False, 2)', None),
    ('length(strict)', 2), ('strict[0]', 251), ('strict[1]', 255),
    ('urlsafe = m.decodeBase64("-_8", True, 2)', None), ('urlsafe[1]', 255),
    ('m.decodeBase64("-_8", True, 1) == None', True),
    ('m.decodeBase64("+/8", False, 2) == None', True),
    ('m.decodeBase64("-_8=", True, 2) == None', True),
    ('m.decodeBase64("AB==", False, 1) == None', True),
    ('m.decodeBase64("éA", True, 1) == None', True),
    ('m.decodeBase64("A A=", False, 2) == None', True),
    ('m.encodeBase64(raw([0, 255, 1]), False)', 'AP8B'),
    ('m.encodeBase64([], True)', ''),
]
for module in ('ed25519', 'mldsa44'):
    CASES[module + '/keys'] = [
        ('generated = m.generate()', None), ('generated.ok', True),
        ('keys = generated.keys', None),
        ('derived = m.publicKey(keys.privateKey)', None), ('derived.ok', True),
        ('equal(derived.publicKey, keys.publicKey)', True),
        ('signature_result = m.sign(keys.privateKey, "SDK example")', None), ('signature_result.ok', True),
        ('m.verify(derived.publicKey, "SDK example", signature_result.signature).valid', True),
        ('m.verify(keys.publicKey, "altered", signature_result.signature).valid', False),
        ('m.publicKey("invalid").ok', False),
    ]
# RFC 8032 section 7.1 test 1 (empty message).
CASES['ed25519/keys'] += [
    ('m.publicKey("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60").publicKey',
     'd75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a'),
    ('m.sign("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", "").signature',
     'e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b'),
]
# RFC 7748 section 6.1: Alice private key and Bob public key.
CASES['x25519/keys'] = [
    ('generated = m.generate()', None), ('generated.ok', True),
    ('m.publicKey(generated.keys.privateKey).ok', True),
    ('m.sharedSecret("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f").sharedSecret',
     '4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742'),
    ('m.publicKey("invalid").ok', False),
]
CASES['x25519/keys'] += [
    ('derived = m.publicKey(generated.keys.privateKey)', None),
    ('equal(derived.publicKey, generated.keys.publicKey)', True),
]
CASES['oqs/keys'] = [
    ('dsa = m.mlDsa44KeyPair()', None),
    ('length(dsa.public_key)', 1312), ('length(dsa.secret_key)', 2560),
    ('signature = m.mlDsa44Sign(dsa.secret_key, [0, 255, 42])', None),
    ('length(signature)', 2420),
    ('m.mlDsa44Verify(dsa.public_key, [0, 255, 42], signature)', True),
    ('m.mlDsa44Verify(dsa.public_key, [0, 255, 43], signature)', False),
    ('m.mlDsa44Verify([], [], [])', False),
    ('empty_signature = m.mlDsa44Sign(dsa.secret_key, [])', None),
    ('m.mlDsa44Verify(dsa.public_key, [], empty_signature)', True),
    ('kem = m.mlKem768KeyPair()', None),
    ('length(kem.public_key)', 1184), ('length(kem.secret_key)', 2400),
    ('encapsulated = m.mlKem768Encapsulate(kem.public_key)', None),
    ('length(encapsulated.ciphertext)', 1088),
    ('recovered = m.mlKem768Decapsulate(encapsulated.ciphertext, kem.secret_key)', None),
    ('length(recovered)', 32),
    ('random = m.randomBytes(16)', None), ('length(random)', 16),
    ('m.cleanse(random)', None), ('random[0]', 0), ('random[15]', 0),
    ('memory = [7, 8, 9]', None), ('m.cleanse(memory)', None),
    ('memory[0]', 0), ('memory[1]', 0), ('memory[2]', 0),
]
CASES['oqs/keys'] += [(f'equal(recovered[{i}], encapsulated.shared_secret[{i}])', True)
                      for i in range(32)]
CASES['device-secret/device-secret'] = [
    ('m.request(\'{"op":"kind"}\')', '{"state":"done","value":"linux"}'),
]

UNEXERCISED = {
    'crypto/stream': 'Exercises empty and chunked digests, independent interleaved streams, copied input bytes, block boundaries and idempotent close. Rejected updates/finishes after retirement and invalid byte inputs are covered by module tests rather than these examples.',
    'crypto/pbkdf2': 'Actual job creation, cancellation, retired IDs and validation are exercised. Completed PBKDF2 derivation output is not exercised.',
    'argon2id/derive': 'Actual job creation, cancellation, retired IDs and validation are exercised. Completed Argon2 derivation output is not exercised.',
    'device-secret/device-secret': 'Queries the actual Linux provider kind only. Secret creation, retrieval and removal are not exercised.',
}
