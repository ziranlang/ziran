"""Check the object header, symbol table offset and function body on every frontend."""
CASES = {
    'elf/elf': [
        ('obj = m.writeFunction("answer", [184, 42, 0, 0, 0, 195])', None),
        ('obj[0]', 127), ('obj[1]', 69), ('obj[2]', 76), ('obj[3]', 70),
        ('obj[4]', 2), ('obj[5]', 1), ('obj[16]', 1), ('obj[18]', 62),
        ('obj[60]', 6), ('obj[64]', 184), ('obj[65]', 42), ('obj[69]', 195),
        ('obj[100]', 18), ('obj[102]', 1), ('obj[112]', 6),
    ],
}
FIXTURES = {'elf/elf': ['modules/elf/ziran_elf.c', 'modules/elf/ziran_elf.h']}
