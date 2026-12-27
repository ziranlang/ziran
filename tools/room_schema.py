"""Generate Kotlin migration inputs for Ziran from additive Room schema exports.

Pass the fully qualified database directory, for example
    python3 tools/room_schema.py ../../kryon/sleep/schemas/xyz.waozi.sleep.SleepDb
Include the resulting Kotlin source in the same Ziran package as the database.
"""

import argparse
import json
from pathlib import Path
import re


def identifier(value):
    if not re.fullmatch(r'[A-Za-z_][A-Za-z_0-9]*', value):
        raise ValueError(f'Unsupported Room identifier {value!r}')
    return value


def column(field):
    name = identifier(field['columnName'])
    affinity = field['affinity']
    if affinity not in ('TEXT', 'INTEGER', 'REAL', 'BLOB'):
        raise ValueError(f'Unsupported affinity for {name}')
    definition = f'`{name}` {affinity}' + (' NOT NULL' if field['notNull'] else '')
    if 'defaultValue' in field:
        value = field['defaultValue']
        if not re.fullmatch(r"-?[0-9]+(?:\.[0-9]+)?|'(?:[^']|'')*'|NULL", value):
            raise ValueError(f'Unsupported default for {name}')
        if value == 'NULL' and field['notNull']:
            raise ValueError(f'NULL default for required column {name}')
        definition += ' DEFAULT ' + value
    return definition


def table_sql(entity):
    table = identifier(entity['tableName'])
    primary = entity['primaryKey']
    if entity.get('indices') or entity.get('foreignKeys') or primary['autoGenerate']:
        raise ValueError(f'Unsupported constraints for {table}')
    columns = [column(field) for field in entity['fields']]
    keys = ', '.join(f'`{identifier(k)}`' for k in primary['columnNames'])
    columns.append(f'PRIMARY KEY({keys})')
    expected = f"CREATE TABLE IF NOT EXISTS `{table}` ({', '.join(columns)})"
    if entity['createSql'].replace('${TABLE_NAME}', table) != expected:
        raise ValueError(f'Unsupported table definition for {table}')
    return expected


def migration(before, after):
    old = {item['tableName']: item for item in before['entities']}
    additions, creates = [], []
    for entity in after['entities']:
        table = entity['tableName']
        previous = old.pop(table, None)
        if previous is None:
            creates.append(table_sql(entity))
            continue
        count = len(previous['fields'])
        if (entity['primaryKey'] != previous['primaryKey'] or
                entity['fields'][:count] != previous['fields']):
            raise ValueError(f'Non-additive change to {table} at version {after["version"]}')
        for field in entity['fields'][count:]:
            if field['notNull'] and 'defaultValue' not in field:
                raise ValueError(f'Missing migration default for {table}.{field["columnName"]}')
            additions.append(f'ALTER TABLE `{table}` ADD COLUMN {column(field)}')
    if old:
        raise ValueError(f'Removed tables {sorted(old)}')
    return additions + creates


def metadata(directory):
    paths = sorted(directory.glob('*.json'), key=lambda path: int(path.stem))
    if not paths:
        raise ValueError('No Room schema exports')
    versions = []
    previous = None
    for number, path in enumerate(paths, 1):
        export = json.loads(path.read_text())
        db = export['database']
        if export['formatVersion'] != 1 or path.stem != str(number) or db['version'] != number:
            raise ValueError(f'Expected Room format 1, version {number} at {path}')
        identity = db['identityHash']
        if not re.fullmatch('[0-9a-f]{32}', identity) or db.get('views'):
            raise ValueError(f'Unsupported database metadata at {path}')
        setup = ['CREATE TABLE IF NOT EXISTS room_master_table (id INTEGER PRIMARY KEY,identity_hash TEXT)',
                 f"INSERT OR REPLACE INTO room_master_table (id,identity_hash) VALUES(42, '{identity}')"]
        if db['setupQueries'] != setup:
            raise ValueError(f'Unexpected Room setup SQL at {path}')
        create = [table_sql(entity) for entity in db['entities']]
        if len({entity['tableName'] for entity in db['entities']}) != len(create):
            raise ValueError(f'Duplicate Room entity at {path}')
        versions.append(dict(identity=identity, upgrade=migration(previous, db) if previous else []))
        previous = db
    tables = []
    for entity in previous['entities']:
        keys = entity['primaryKey']['columnNames']
        columns = []
        for field in entity['fields']:
            name = field['columnName']
            columns.append([name, field['affinity'], int(field['notNull']), field.get('defaultValue'),
                            keys.index(name) + 1 if name in keys else 0])
        tables.append(dict(name=entity['tableName'], columns=columns))
    return dict(versions=versions, create=create, tables=tables, setup=setup)


def generate(directory):
    *package, name = [identifier(part) for part in directory.name.split('.')]
    if not package:
        raise ValueError('Expected a fully qualified Room database directory')
    data = json.dumps(metadata(directory), separators=(',', ':'), ensure_ascii=False)
    literal = json.dumps(data, ensure_ascii=False).replace('$', '\\$')
    return f'package {".".join(package)}\n\ninternal val zxRoomSchema_{name} = {literal}\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    print(generate(parser.parse_args().directory), end='')
