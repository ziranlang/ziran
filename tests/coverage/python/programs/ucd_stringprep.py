# Covers: stdlib.stringprep
import stringprep as prep

for ch in 'AßİµΐςK℉℃\u037a\u03d2\u2121\ufb03\u2162\u33c6\U0001d400\U0001d7a9😀':
    print(ord(ch), prep.map_table_b2(ch), prep.map_table_b3(ch))
for ch in ('a', ' ', '\u001f', '\u0085', '\u00a0', '\u00ad', '\u200b', '\u2028',
           '\u206a', '\ue000', '\ufdd0', '\ufdef', '\ufdf0', '\U0002fffe', '\ufffd',
           '\u2ff0', '\u0340', '\u05d0', '\u0630', '\u0939', '\ufe0f', '\U000e0021', '😀'):
    print(ord(ch), prep.in_table_a1(ch), prep.in_table_b1(ch),
          prep.in_table_c11(ch), prep.in_table_c12(ch), prep.in_table_c11_c12(ch),
          prep.in_table_c21(ch), prep.in_table_c22(ch), prep.in_table_c21_c22(ch),
          prep.in_table_c3(ch), prep.in_table_c4(ch), prep.in_table_c5(ch),
          prep.in_table_c6(ch), prep.in_table_c7(ch), prep.in_table_c8(ch),
          prep.in_table_c9(ch), prep.in_table_d1(ch), prep.in_table_d2(ch))
