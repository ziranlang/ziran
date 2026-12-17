import requests

response = requests.get("https://ziran-lang.org/core", timeout=10)
print(response.status_code)
