# Covers: stdlib.token stdlib.token.AMPER stdlib.token.AMPEREQUAL stdlib.token.AT stdlib.token.ATEQUAL stdlib.token.CIRCUMFLEX stdlib.token.CIRCUMFLEXEQUAL stdlib.token.COLON stdlib.token.COLONEQUAL stdlib.token.COMMA stdlib.token.COMMENT stdlib.token.DEDENT stdlib.token.DOT stdlib.token.DOUBLESLASH stdlib.token.DOUBLESLASHEQUAL stdlib.token.DOUBLESTAR stdlib.token.DOUBLESTAREQUAL stdlib.token.ELLIPSIS stdlib.token.ENCODING stdlib.token.ENDMARKER stdlib.token.EQEQUAL stdlib.token.EQUAL stdlib.token.ERRORTOKEN stdlib.token.EXACT_TOKEN_TYPES stdlib.token.EXCLAMATION stdlib.token.FSTRING_END stdlib.token.FSTRING_MIDDLE stdlib.token.FSTRING_START stdlib.token.GREATER stdlib.token.GREATEREQUAL stdlib.token.INDENT stdlib.token.ISEOF stdlib.token.ISNONTERMINAL stdlib.token.ISTERMINAL stdlib.token.LBRACE stdlib.token.LEFTSHIFT stdlib.token.LEFTSHIFTEQUAL stdlib.token.LESS stdlib.token.LESSEQUAL stdlib.token.LPAR stdlib.token.LSQB stdlib.token.MINEQUAL stdlib.token.MINUS stdlib.token.NAME stdlib.token.NEWLINE stdlib.token.NL stdlib.token.NOTEQUAL stdlib.token.NT_OFFSET stdlib.token.NUMBER stdlib.token.N_TOKENS stdlib.token.OP stdlib.token.PERCENT stdlib.token.PERCENTEQUAL stdlib.token.PLUS stdlib.token.PLUSEQUAL stdlib.token.RARROW stdlib.token.RBRACE stdlib.token.RIGHTSHIFT stdlib.token.RIGHTSHIFTEQUAL stdlib.token.RPAR stdlib.token.RSQB stdlib.token.SEMI stdlib.token.SLASH stdlib.token.SLASHEQUAL stdlib.token.SOFT_KEYWORD stdlib.token.STAR stdlib.token.STAREQUAL stdlib.token.STRING stdlib.token.TILDE stdlib.token.TYPE_COMMENT stdlib.token.TYPE_IGNORE stdlib.token.VBAR stdlib.token.VBAREQUAL stdlib.token.tok_name
import token
from token import NAME, tok_name, EXACT_TOKEN_TYPES as exact

print(token.__name__, len(token.__all__), len(tok_name), len(exact))
print(tok_name is token.tok_name, exact is token.EXACT_TOKEN_TYPES)
for code, name in tok_name.items():
    print(code, name, getattr(token, name), token.ISTERMINAL(code), token.ISNONTERMINAL(code), token.ISEOF(code))
for op, code in exact.items():
    print(op, code, tok_name[code])
print(NAME, token.FSTRING_MIDDLE, token.EXCLAMATION, token.N_TOKENS)

# Check each token number against its reverse name and terminal classification.
for code in (
    token.AMPER, token.AMPEREQUAL, token.AT, token.ATEQUAL, token.CIRCUMFLEX,
    token.CIRCUMFLEXEQUAL, token.COLON, token.COLONEQUAL, token.COMMA, token.COMMENT,
    token.DEDENT, token.DOT, token.DOUBLESLASH, token.DOUBLESLASHEQUAL, token.DOUBLESTAR,
    token.DOUBLESTAREQUAL, token.ELLIPSIS, token.ENCODING, token.ENDMARKER, token.EQEQUAL,
    token.EQUAL, token.ERRORTOKEN, token.EXCLAMATION, token.FSTRING_END,
    token.FSTRING_MIDDLE, token.FSTRING_START, token.GREATER, token.GREATEREQUAL,
    token.INDENT, token.LBRACE, token.LEFTSHIFT, token.LEFTSHIFTEQUAL, token.LESS,
    token.LESSEQUAL, token.LPAR, token.LSQB, token.MINEQUAL, token.MINUS, token.NAME,
    token.NEWLINE, token.NL, token.NOTEQUAL, token.NT_OFFSET, token.NUMBER,
    token.N_TOKENS, token.OP, token.PERCENT, token.PERCENTEQUAL, token.PLUS,
    token.PLUSEQUAL, token.RARROW, token.RBRACE, token.RIGHTSHIFT, token.RIGHTSHIFTEQUAL,
    token.RPAR, token.RSQB, token.SEMI, token.SLASH, token.SLASHEQUAL, token.SOFT_KEYWORD,
    token.STAR, token.STAREQUAL, token.STRING, token.TILDE, token.TYPE_COMMENT,
    token.TYPE_IGNORE, token.VBAR, token.VBAREQUAL,
):
    print(code, token.tok_name[code], token.ISTERMINAL(code), token.ISNONTERMINAL(code), token.ISEOF(code))
