"""Check ELF identity, instruction encoding, PC-relative fixups and data bytes."""
CASES = {
    'asm/asm': [
        (r'obj = m.assemble(".globl answer\nanswer: mov $42, %eax\njmp 1f\n.byte 0\n1: ret\n")', None),
        ('obj[0]', 127), ('obj[1]', 69), ('obj[2]', 76), ('obj[3]', 70),
        ('obj[16]', 1), ('obj[18]', 62), ('obj[64]', 184), ('obj[65]', 42),
        ('obj[69]', 233), ('obj[70]', 1), ('obj[75]', 195),
        (r'intel = m.assemble(".intel_syntax noprefix\nmov rax, [rdi+8*rsi-4]\nret")', None),
        ('intel[64]', 72), ('intel[65]', 139), ('intel[66]', 68), ('intel[67]', 247),
        ('intel[68]', 252), ('intel[69]', 195),
        (r'data = m.assemble(".ascii \"π😀\"")', None),
        ('data[64]', 207), ('data[65]', 128), ('data[66]', 240), ('data[69]', 128),
    ],
}
FIXTURES = {'asm/asm': ['modules/asm/' + path for path in (
    'encoding.h', 'encoding.inc', 'expand.inc', 'ziran_asm.h', 'ziran_asm.c')]
    + ['modules/elf/ziran_elf.c', 'modules/elf/ziran_elf.h', 'modules/bytes/ieee754.h']}
