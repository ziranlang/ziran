# Covers: stdlib.tokenize stdlib.tokenize.AMPER stdlib.tokenize.AMPEREQUAL stdlib.tokenize.AT stdlib.tokenize.ATEQUAL stdlib.tokenize.CIRCUMFLEX stdlib.tokenize.CIRCUMFLEXEQUAL stdlib.tokenize.COLON stdlib.tokenize.COLONEQUAL stdlib.tokenize.COMMA stdlib.tokenize.COMMENT stdlib.tokenize.DEDENT stdlib.tokenize.DOT stdlib.tokenize.DOUBLESLASH stdlib.tokenize.DOUBLESLASHEQUAL stdlib.tokenize.DOUBLESTAR stdlib.tokenize.DOUBLESTAREQUAL stdlib.tokenize.ELLIPSIS stdlib.tokenize.ENCODING stdlib.tokenize.ENDMARKER stdlib.tokenize.EQEQUAL stdlib.tokenize.EQUAL stdlib.tokenize.ERRORTOKEN stdlib.tokenize.EXACT_TOKEN_TYPES stdlib.tokenize.EXCLAMATION stdlib.tokenize.FSTRING_END stdlib.tokenize.FSTRING_MIDDLE stdlib.tokenize.FSTRING_START stdlib.tokenize.GREATER stdlib.tokenize.GREATEREQUAL stdlib.tokenize.INDENT stdlib.tokenize.ISEOF stdlib.tokenize.ISNONTERMINAL stdlib.tokenize.ISTERMINAL stdlib.tokenize.LBRACE stdlib.tokenize.LEFTSHIFT stdlib.tokenize.LEFTSHIFTEQUAL stdlib.tokenize.LESS stdlib.tokenize.LESSEQUAL stdlib.tokenize.LPAR stdlib.tokenize.LSQB stdlib.tokenize.MINEQUAL stdlib.tokenize.MINUS stdlib.tokenize.NAME stdlib.tokenize.NEWLINE stdlib.tokenize.NL stdlib.tokenize.NOTEQUAL stdlib.tokenize.NT_OFFSET stdlib.tokenize.NUMBER stdlib.tokenize.N_TOKENS stdlib.tokenize.OP stdlib.tokenize.PERCENT stdlib.tokenize.PERCENTEQUAL stdlib.tokenize.PLUS stdlib.tokenize.PLUSEQUAL stdlib.tokenize.RARROW stdlib.tokenize.RBRACE stdlib.tokenize.RIGHTSHIFT stdlib.tokenize.RIGHTSHIFTEQUAL stdlib.tokenize.RPAR stdlib.tokenize.RSQB stdlib.tokenize.SEMI stdlib.tokenize.SLASH stdlib.tokenize.SLASHEQUAL stdlib.tokenize.SOFT_KEYWORD stdlib.tokenize.STAR stdlib.tokenize.STAREQUAL stdlib.tokenize.STRING stdlib.tokenize.TILDE stdlib.tokenize.TYPE_COMMENT stdlib.tokenize.TYPE_IGNORE stdlib.tokenize.VBAR stdlib.tokenize.VBAREQUAL stdlib.tokenize.tok_name
import tokenize as lex

# Tokenize reexports the token table, predicates and operator spellings.
for code in (
    lex.AMPER, lex.AMPEREQUAL, lex.AT, lex.ATEQUAL, lex.CIRCUMFLEX, lex.CIRCUMFLEXEQUAL,
    lex.COLON, lex.COLONEQUAL, lex.COMMA, lex.COMMENT, lex.DEDENT, lex.DOT,
    lex.DOUBLESLASH, lex.DOUBLESLASHEQUAL, lex.DOUBLESTAR, lex.DOUBLESTAREQUAL,
    lex.ELLIPSIS, lex.ENCODING, lex.ENDMARKER, lex.EQEQUAL, lex.EQUAL, lex.ERRORTOKEN,
    lex.EXCLAMATION, lex.FSTRING_END, lex.FSTRING_MIDDLE, lex.FSTRING_START,
    lex.GREATER, lex.GREATEREQUAL, lex.INDENT, lex.LBRACE, lex.LEFTSHIFT,
    lex.LEFTSHIFTEQUAL, lex.LESS, lex.LESSEQUAL, lex.LPAR, lex.LSQB, lex.MINEQUAL,
    lex.MINUS, lex.NAME, lex.NEWLINE, lex.NL, lex.NOTEQUAL, lex.NT_OFFSET, lex.NUMBER,
    lex.N_TOKENS, lex.OP, lex.PERCENT, lex.PERCENTEQUAL, lex.PLUS, lex.PLUSEQUAL,
    lex.RARROW, lex.RBRACE, lex.RIGHTSHIFT, lex.RIGHTSHIFTEQUAL, lex.RPAR, lex.RSQB,
    lex.SEMI, lex.SLASH, lex.SLASHEQUAL, lex.SOFT_KEYWORD, lex.STAR, lex.STAREQUAL,
    lex.STRING, lex.TILDE, lex.TYPE_COMMENT, lex.TYPE_IGNORE, lex.VBAR, lex.VBAREQUAL,
):
    print(code, lex.tok_name[code], lex.ISTERMINAL(code), lex.ISNONTERMINAL(code), lex.ISEOF(code))
for op, code in lex.EXACT_TOKEN_TYPES.items():
    print(op, lex.tok_name[code])
