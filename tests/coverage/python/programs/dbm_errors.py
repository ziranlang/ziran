# Covers: stdlib.dbm stdlib.dbm.dumb.error
import dbm.dumb as dd

try:
    dd.open('data','x')
except ValueError as e:
    print(str(e))
try:
    dd.open('data','r')
except FileNotFoundError:
    print('missing')
with dd.open('data','c') as d:
    for key,value in [(5,'a'),('k',4)]:
        try:
            d[key]=value
        except TypeError as e:
            print(str(e))
    d['a']='a'
    try:
        print(d['b'])
    except KeyError as e:
        print(e.args)
with dd.open('data','r') as d:
    try:
        d['a']='new'
    except dd.error as e:
        print(str(e))
    try:
        del d['a']
    except dd.error as e:
        print(str(e))
print(d.close())
try:
    print(len(d))
except dd.error as e:
    print(str(e))
