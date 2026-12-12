# Source security reviews

Security modules carry `audit/README.md` for the review and `audit/report.json`
for the same dated findings in a machine-readable format. The author identifies
what was inspected, which findings remain open, what changed on the reviewed
paths, and what requires separate review. The reports describe internal,
Codex-assisted source reviews.

From the Ziran checkout, run `tools/audit-security` for current coverage,
`tools/audit-security --json` for machine-readable status, or
`tools/audit-security --require-reviewed crypto sync` to verify that specific
reports still cover the checked-out source. The default inventory includes the
core security modules and every module with an `audit/` directory. A report
records the Git baseline and SHA-256 of each inspected source file. The coverage
check reports changed files as stale and lists unreviewed source files
explicitly. The inventory includes provider source, native and service
descriptors, and package manifests. The report identifies any supporting tests
and examples.

Record a finding with its severity, status, affected files, observed source
behavior and recommendation. A review remains incomplete when areas in scope
are open. A reviewed module can have open findings. The per-module limitations
record any dependencies, deployment assumptions and behavior beyond inspection.

## Post-quantum scope

FIPS 203 specifies ML-KEM. FIPS 204 specifies ML-DSA. Review the errata linked by
the respective publication pages alongside the specifications. NIST's October
2026 final transition report identifies uses of traditional public-key
cryptography that need migration.
[FIPS 203](https://csrc.nist.gov/pubs/fips/203/final),
[FIPS 204](https://csrc.nist.gov/pubs/fips/204/final),
[NIST IR 8547](https://csrc.nist.gov/pubs/ir/8547/final).

For protocols that use a KEM, review how they establish ownership of static
encapsulation keys, confirm the shared key where applicable, and handle shared
and derived keys throughout their lifetime.
[NIST SP 800-227, sections 4.2–4.4](https://nvlpubs.nist.gov/nistpubs/SpecialPublications/NIST.SP.800-227.pdf#page=25).

Mesh collection-key envelopes use ML-KEM-768 and ChaCha20-Poly1305. Updated
clients use separate ML-DSA-44 keys for account and device signatures. The
updated server accepts Ed25519 device and delegate proofs through December 12,
2027 UTC so older Inbe and Breeze clients can sync during the transition. The
active module inventory excludes the archived Ed25519 and X25519 providers.
The dated reports still describe the versions they reviewed.

The NSA CNSA 2.0 profile for National
Security Systems calls for ML-KEM-1024, ML-DSA-87, AES-256 and SHA-384 or SHA-512.
Record algorithm conformance, operating environment, key management and
cryptographic-module validation independently.
[NSA CNSA Suite 2.0 parameters](https://www.nsa.gov/Portals/75/documents/CNSA%20Suite%20documents%2009-2026/CSI_CNSA_2.0_FAQ_.pdf#page=3).

The NSA's December 2, 2026 advisory calls for immediate transition work on
National Security Systems. It asks operators to inventory public-key
dependencies, prioritize long-lived hardware and firmware trust, and track
migration. The earlier reviews record the remaining device-signature and transport
dependencies against this guidance.
[NSA immediate actions advisory](https://www.nsa.gov/Press-Room/Press-Releases-Statements/Press-Release-View/Article/4662430/NSA-advises-immediate-transition-to-post-quantum-cryptography-to-protect-nation/).
