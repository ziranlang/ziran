# Covers: package.yaml
import yaml
print(yaml.safe_load('n: 3')['n'])
config = yaml.safe_load('''---
services:
  - name: "local #1"
    ports: [80, 8080]
  - name: 'other'
    ports: []
flags: {active: true, limit: null} # comment
''')
print(config['services'][0]['name'], config['services'][0]['ports'])
print(config['services'][1]['ports'], config['flags']['active'], config['flags']['limit'])
