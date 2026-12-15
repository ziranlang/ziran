# Covers: package.requests
import requests
print(requests.Request('GET', 'https://ziran-lang.org/coverage').prepare().method)
