"""Check ELF and COFF identity, instruction encoding, PC-relative fixups and data bytes."""
CASES = {
    'asm/asm': [
        (r'win = m.assembleCoff(".seh_proc addone\naddone: push %rbp\n.seh_pushreg %rbp\n.seh_endprologue\npop %rbp\nret\n.seh_endproc")', None),
        ('win[0]', 100), ('win[1]', 134), ('win[2]', 3), ('win[3]', 0),
        (r'obj = m.assemble(".globl answer\nanswer: mov $42, %eax\njmp 1f\n.byte 0\n1: ret\n")', None),
        ('obj[0]', 127), ('obj[1]', 69), ('obj[2]', 76), ('obj[3]', 70),
        ('obj[16]', 1), ('obj[18]', 62), ('obj[64]', 184), ('obj[65]', 42),
        ('obj[69]', 233), ('obj[70]', 1), ('obj[75]', 195),
        (r'intel = m.assemble(".intel_syntax noprefix\nmov rax, [rdi+8*rsi-4]\nret")', None),
        ('intel[64]', 72), ('intel[65]', 139), ('intel[66]', 68), ('intel[67]', 247),
        ('intel[68]', 252), ('intel[69]', 195),
        (r'vector = m.assemble("vaddps %ymm3,%ymm2,%ymm1\nvzeroupper")', None),
        ('vector[64]', 197), ('vector[65]', 236), ('vector[66]', 88), ('vector[67]', 203),
        ('vector[68]', 197), ('vector[69]', 248), ('vector[70]', 119),
        (r'wide = m.assemble("fld1\nvaddps %zmm3,%zmm6,%zmm2{%k3}{z}")', None),
        ('wide[64]', 217), ('wide[65]', 232), ('wide[66]', 98), ('wide[67]', 241),
        ('wide[68]', 76), ('wide[69]', 203), ('wide[70]', 88), ('wide[71]', 211),
        (r'modes = m.assemble(".code16\nmovw (%bx,%si),%ax\n.code32\nmovl (%ebx),%eax\n.code64\nret")', None),
        ('modes[64]', 139), ('modes[65]', 0), ('modes[66]', 139), ('modes[67]', 3), ('modes[68]', 195),
        (r'data = m.assemble(".ascii \"π😀\"")', None),
        ('data[64]', 207), ('data[65]', 128), ('data[66]', 240), ('data[69]', 128),
    ],
}
FIXTURES = {'asm/asm': ['modules/asm/' + path for path in (
    'encoding.h', 'encoding.inc', 'vector.inc', 'x87.inc', 'evex.inc', 'expand.inc',
    'coff.inc', 'seh.inc', 'branch.inc', 'system.inc', 'amx.inc', 'mpx.inc', 'special.inc', 'hints.inc', 'legacy.inc', 'implicit.inc', 'knc.inc', 'vsib.inc', 'mvex.inc', 'xop.inc', 'ziran_asm.h', 'ziran_asm.c')]
    + ['modules/elf/ziran_elf.c', 'modules/elf/ziran_elf.h', 'modules/bytes/ieee754.h']}
