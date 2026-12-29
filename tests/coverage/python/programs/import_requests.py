# Covers: package.requests
import requests
print(requests.Request('GET', 'https://ziran.run/coverage').prepare().method)
