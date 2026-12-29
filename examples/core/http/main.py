import requests

response = requests.get("https://ziran.run/core", timeout=10)
print(response.status_code)
