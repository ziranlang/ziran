# Covers: stdlib.xmlrpc.client.Decimal.logical_and stdlib.xmlrpc.client.Decimal.logical_or stdlib.xmlrpc.client.Decimal.logical_xor stdlib.xmlrpc.client.Decimal.logical_invert stdlib.xmlrpc.client.Decimal.rotate stdlib.xmlrpc.client.Decimal.shift stdlib.xmlrpc.client.Decimal.logb stdlib.xmlrpc.client.Decimal.remainder_near stdlib.xmlrpc.client.Decimal.next_minus stdlib.xmlrpc.client.Decimal.next_plus stdlib.xmlrpc.client.Decimal.next_toward stdlib.xmlrpc.client.Decimal.sqrt stdlib.xmlrpc.client.Decimal.exp stdlib.xmlrpc.client.Decimal.ln stdlib.xmlrpc.client.Decimal.log10
# Calls: stdlib.decimal.Decimal.logical_and stdlib.decimal.Decimal.logical_or stdlib.decimal.Decimal.logical_xor stdlib.decimal.Decimal.logical_invert stdlib.decimal.Decimal.rotate stdlib.decimal.Decimal.shift stdlib.decimal.Decimal.logb stdlib.decimal.Decimal.remainder_near stdlib.decimal.Decimal.next_minus stdlib.decimal.Decimal.next_plus stdlib.decimal.Decimal.next_toward stdlib.decimal.Decimal.sqrt stdlib.decimal.Decimal.exp stdlib.decimal.Decimal.ln stdlib.decimal.Decimal.log10 stdlib.decimal.Context.logical_and stdlib.decimal.Context.logical_or stdlib.decimal.Context.logical_xor stdlib.decimal.Context.logical_invert stdlib.decimal.Context.rotate stdlib.decimal.Context.shift stdlib.decimal.Context.logb stdlib.decimal.Context.remainder_near stdlib.decimal.Context.next_minus stdlib.decimal.Context.next_plus stdlib.decimal.Context.next_toward stdlib.decimal.Context.sqrt stdlib.decimal.Context.exp stdlib.decimal.Context.ln stdlib.decimal.Context.log10
import decimal as d
import xmlrpc.client as rpc


def flags(context):
    return sorted(k.__name__ for k, v in context.flags.items() if v)


def check(c, a, b):
    c.clear_flags()
    print(c.logical_and(a, b), a.logical_and(b, context=c), rpc.Decimal.logical_and(a, b, c))
    print(c.logical_or(a, b), a.logical_or(b, context=c), rpc.Decimal.logical_or(a, b, c))
    print(c.logical_xor(a, b), a.logical_xor(b, context=c), rpc.Decimal.logical_xor(a, b, c))
    print(c.logical_invert(a), a.logical_invert(context=c), rpc.Decimal.logical_invert(a, c))
    print(c.rotate(a, b), a.rotate(b, context=c), rpc.Decimal.rotate(a, b, c))
    print(c.shift(a, b), a.shift(b, context=c), rpc.Decimal.shift(a, b, c))
    print(c.logb(a), a.logb(context=c), rpc.Decimal.logb(a, c))
    print(c.remainder_near(a, b), a.remainder_near(b, context=c), rpc.Decimal.remainder_near(a, b, c))
    print(c.next_minus(a), a.next_minus(context=c), rpc.Decimal.next_minus(a, c))
    print(c.next_plus(a), a.next_plus(context=c), rpc.Decimal.next_plus(a, c))
    print(c.next_toward(a, b), a.next_toward(b, context=c), rpc.Decimal.next_toward(a, b, c))
    print(c.sqrt(a), a.sqrt(context=c), rpc.Decimal.sqrt(a, c))
    print(c.exp(a), a.exp(context=c), rpc.Decimal.exp(a, c))
    print(c.ln(a), a.ln(context=c), rpc.Decimal.ln(a, c))
    print(c.log10(a), a.log10(context=c), rpc.Decimal.log10(a, c))
    print(flags(c))


for precision in (3, 9):
    context = d.Context(prec=precision, Emin=-4, Emax=5)
    context.clear_traps()
    for left, right in [('101101', '101'), ('101', '10'), ('101', '0'), ('-12.30', '2'),
                        ('-0.00', '-1'), ('0', '-0'), ('1', '-2'), ('1.00', '1.0'),
                        ('7', '2'), ('5', '-2'), ('-3.5', '1'), ('6.25', '3'),
                        ('-Infinity', '2'), ('1E-9', '-1'), ('Infinity', 'Infinity'),
                        ('9.997E+5', '2'), ('NaN4', '5'), ('0', 'sNaN2')]:
        check(context, d.Decimal(left), d.Decimal(right))

with d.localcontext(prec=5) as c:
    print(d.Decimal('101').logical_invert(), d.Decimal('12345').rotate(-1))
    print(c.shift(122, 2), c.logical_or(100, 11), c.remainder_near(35, 6))
    try:
        c.logical_and(200, 1)
    except d.InvalidOperation as error:
        print(type(error).__name__, c.flags[d.InvalidOperation])
