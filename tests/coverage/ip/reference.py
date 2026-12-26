import ipaddress
import json
import sys


def observe(text):
    try:
        if ' ' in text:
            prefix, address = text.split(' ')
            return 'yes' if ipaddress.ip_address(address) in ipaddress.ip_network(prefix, strict=False) else 'no'
        if '/' in text:
            return str(ipaddress.ip_network(text, strict=False))
        return str(ipaddress.ip_address(text))
    except ValueError:
        return 'reject'


print(json.dumps([observe(text) for text in json.loads(sys.argv[1])]))
