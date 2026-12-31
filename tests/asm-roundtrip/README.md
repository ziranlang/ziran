# Assembly round trips

From the SDK root on x86-64 Linux, run `python3 tests/asm-roundtrip/verify.py`.
Requires Python 3, Clang 19, `ld.lld-19`, GNU `nm`, NASM, `qemu-arm` and
`qemu-aarch64`. Missing tools and failed commands fail the suite.

Each fixture returns a distinct nonzero exit status. Clang or NASM assembles
an independent reference, which must produce the known status without output.
The test builds one ZX image, deletes its input, runs the image and exports
that same image to all three architectures. Both ARM targets run under QEMU
user mode. x86-64 runs directly on the host.

The exported object contains ZX functions, not a Linux entry point. The test
locates the single module's `__c_main` by its saved function index and links
its generated typed body to a freestanding caller. LLD discards unreachable
managed wrappers. The caller passes a call budget and null memory and trace
pointers, so keep these cases self-contained and scalar. A generated failure
traps. No reference object or ZX interpreter is linked into the exported run.
