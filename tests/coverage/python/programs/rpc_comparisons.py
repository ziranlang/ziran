# Covers: stdlib.xmlrpc.client.Decimal.compare stdlib.xmlrpc.client.Decimal.compare_signal stdlib.xmlrpc.client.Decimal.compare_total stdlib.xmlrpc.client.Decimal.compare_total_mag stdlib.xmlrpc.client.Decimal.max stdlib.xmlrpc.client.Decimal.max_mag stdlib.xmlrpc.client.Decimal.min stdlib.xmlrpc.client.Decimal.min_mag
import xmlrpc.client as rpc
from decimal import Context

context = Context(prec=4, traps=[])
for a, b in [('2.00', '2.0'), ('-0', '0'), ('-17.5', '8'), ('NaN2', 'sNaN4')]:
    left, right = rpc.Decimal(a), rpc.Decimal(b)
    print(rpc.Decimal.compare(left, right, context), rpc.Decimal.compare_signal(left, right, context))
    print(rpc.Decimal.compare_total(left, right), rpc.Decimal.compare_total_mag(left, right))
    print(rpc.Decimal.max(left, right, context), rpc.Decimal.max_mag(left, right, context))
    print(rpc.Decimal.min(left, right, context), rpc.Decimal.min_mag(left, right, context))
