"""Publish database behavior and upstream API inventories without merging scores."""
from hashlib import sha256
from html import escape
from importlib.util import module_from_spec, spec_from_file_location
import json
from pathlib import Path
import re
from urllib.parse import urlencode

import site_assembly
import site_evidence

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'tests/coverage/databases'

spec = spec_from_file_location('database_inventory', DATA / 'inventory.py')
inventory = module_from_spec(spec)
spec.loader.exec_module(inventory)
TAGS = {'sqlite': 'SQLite 3.50.4', 'sqlite-extensions': 'SQLite 3.50.4',
        **{key: row[1] for key, row in inventory.SOURCES.items()},
        'database-calls': 'C client tests'}


def sqlite(extended=False):
    report = DATA / 'sqlite' / ('extensions.json' if extended else 'results.json')
    suite = json.loads(report.read_bytes())
    if ('modules/sqlite/build-linux.py' in suite['inputs']) != extended:
        raise ValueError('Incorrect SQLite engine profile')
    if suite['reference'] != TAGS['sqlite'] or not suite['inputs']:
        raise ValueError('Missing SQLite measurement inputs or unexpected reference')
    for path, digest in suite['inputs'].items():
        source = (ROOT / path).resolve()
        if not source.is_relative_to(ROOT) or not source.is_file() or sha256(source.read_bytes()).hexdigest() != digest:
            site_evidence.changed(str(report.relative_to(ROOT)), f'Rerun SQLite coverage after changes to {path}')
    return suite


# Classify public entry points by use while keeping upstream export lists intact.
# A function has exactly one primary group, with specific matches first.
CLIENT_GROUPS = {
    'sqlite-c': ('sqlite3_', {
        'Parameters': r'bind_|clear_bindings|transfer_bindings',
        'Result columns': r'column_|data_count|table_column_metadata',
        'Statements and queries': r'prepare|stmt_|step|reset$|finalize|exec|next_stmt|expanded_sql|normalized_sql|sql$|complete|get_table|free_table|expired',
        'Values': r'value_',
        'SQL functions and collations': r'result_|aggregate_|create_(?:window_|function|collation)|collation_|context_|user_data|overload_|(?:get|set)_auxdata',
        'Virtual tables': r'vtab_|declare_vtab|create_module|drop_modules|rtree_',
        'Strings and keywords': r'str|keyword_|v?snprintf|v?mprintf',
        'Connections': r'open|close|db_|busy_|interrupt|is_interrupted|limit|(?:get|set)_clientdata|set_authorizer',
        'Transactions and changes': r'changes|total_changes|(?:set_)?last_insert|txn_|get_autocommit|preupdate_|wal_|(?:commit|rollback|update)_hook|unlock_notify',
        'Storage and backups': r'backup_|blob_|snapshot_|(?:de)?serialize|vfs_|uri_|file|(?:create|free)_filename|database_file|win32_',
        'Memory and locking': r'malloc|realloc|msize|free$|memory_|mutex_|release_memory|(?:hard|soft)_heap',
        'Diagnostics': r'err|extended_|log|profile|trace|status|system_errno|progress_',
        'Extensions': r'.*extension',
    }),
    'postgresql': ('PQ', {
        'Connections': r'conn|finish|status|reset|ping|setdb|user|pass|host|port|socket|db$|tty|options|transactionStatus|backendPID|serverVersion|protocolVersion|parameterStatus',
        'Cancellation': r'.*[Cc]ancel',
        'Transport security': r'.*(?:SSL|ssl|gss|GSS|Password)',
        'Pipelines': r'.*[Pp]ipeline',
        'COPY': r'(?:get|put)(?:Copy|line|nbytes)|endcopy',
        'Queries and statements': r'exec|send|prepare|describe|close|fn$|flush|consumeInput|isBusy|[is].*nonblocking|set.*Mode',
        'Results and fields': r'result|resStatus|cmd|clear|copyResult|makeEmpty|setResult|setvalue|get(?:Result|isnull|value|length)|n(?:fields|tuples|params)|f(?:format|mod|name|number|size|table|type)|paramtype|binaryTuples|oid|print|displayTuples',
        'Encoding and escaping': r'escape|unescape|mblen|dsplen|.*[Ee]ncoding',
        'Diagnostics and events': r'error|trace|untrace|notifies|set(?:Notice|Trace|Error)|.*Event',
    }),
    'mysql': ('mysql_', {
        'Prepared statements': r'stmt_|bind_param',
        'Results and fields': r'result_metadata|fetch_|field_|row_|num_|data_seek|free_result|store_result|use_result|more_results|next_result|eof|affected_rows|insert_id',
        'Transactions': r'autocommit|commit|rollback|savepoint|release_savepoint',
        'Queries': r'(?:real_|send_)?query|read_query_result|list_',
        'Encoding and escaping': r'(?:real_)?escape_|hex_string|.*character_set',
        'Connections': r'real_connect|init$|close|change_user|select_db|reset_connection|ping|options|get_option|get_ssl_cipher|ssl_|.*ssl_session|session_|set_server_option',
        'Diagnostics': r'err|warning_|sqlstate|debug|dump_debug|info$|stat$',
        'Plugins and replication': r'.*plugin|binlog_',
    }),
    'duckdb': ('duckdb_', {
        'Arrow': r'.*arrow',
        'Appenders': r'append|destroy_appender',
        'Functions and extensions': r'.*(?:function|replacement_scan)|(?:bind|init)_(?:get|set|add)_',
        'Prepared statements': r'prepare|destroy_prepare|execute_prepared|bind_|clear_bindings|nparams|param|extract_statements|destroy_extracted',
        'Vectors and chunks': r'.*(?:vector|data_chunk)|validity_|string_t_|string_is_',
        'Logical types': r'(?:(?:create|destroy|register)_)?(?:logical|list|array|map|union|enum|struct|decimal)_type|enum_|get_type_id|get_value_type',
        'Connections and configuration': r'open|connect|disconnect|close|.*(?:config|cache)|library_version',
        'Execution and profiling': r'.*(?:pending|task|profiling|execution)|interrupt|query_progress',
        'Queries and results': r'query|result_|destroy_result|column_|row_|rows_|fetch_|stream_|value_|nullmask_|table_description',
        'Date and time': r'(?:is_finite_|from_|to_|create_|get_)(?:date|time|interval)',
        'Numeric conversions': r'.*_to_(?:double|decimal|u?hugeint)|decimal_',
        'Values': r'create_|get_|destroy_value|is_null_value',
    }),
}


def client_group(key, name, export):
    # The documentation of MariaDB has groups of its own.
    if key not in CLIENT_GROUPS:
        return export
    prefix, groups = CLIENT_GROUPS[key]
    if not name.startswith(prefix) or export in ('Nonblocking API', 'Undocumented exports'):
        return export
    symbol = name[len(prefix):]
    return next((group for group, pattern in groups.items() if re.match(pattern, symbol)), 'General utilities')


def client_suite(key, row, client, url):
    names = {name for name, _ in row['functions']}
    if client['sha256'] != row['sha256'] or names != client['functions'].keys():
        raise ValueError(f'Stale client evidence for {key}')
    header = client['header']
    diagnostic = client['diagnostic']
    if diagnostic and diagnostic != f'client.c:1: cannot find included file {header}':
        raise ValueError(f'Unexpected header failure for {key}')
    includes = ', '.join(f'<{name}>' for name in client['headers'])
    features, results = [], []
    for name, export in row['functions']:
        group = client_group(key, name, export)
        case = client['functions'][name]
        status, reason = case['status'], case['reason']
        excluded = inventory.NOT_APPLICABLE.get(key, {}).get(name)
        if excluded or status == 'untested':
            if (status, reason) != ('untested', excluded):
                raise ValueError(f'Rerun client.py after changes to the exclusions for {name}')
            features.append(dict(id=name, name=name + '()', url=url, category=group, cases=[], status=status,
                                 reason=excluded))
            continue
        if (status != ('fail' if reason else 'pass') or
                bool(diagnostic) != (reason == 'missing-header')):
            raise ValueError(f'Inconsistent build result for {name}')
        case_id = 'zx-' + name
        features.append(dict(id=name, name=name + '()', url=url, category=group, cases=[case_id], status=status))
        detail = diagnostic or reason or f'Built a ZX image referencing &{name} with {includes}.'
        results.append(dict(id=case_id, status=status, detail=detail))
    return dict(features=features, results=results, utc=client['utc'], source_sha256=row['sha256'])


def execution_suite(data, clients, snapshot):
    if snapshot.get('inputs') != inventory.call_inputs(ROOT):
        raise ValueError('Rerun database calls.py after changes to client inputs')
    if data.keys() != snapshot['clients'].keys():
        raise ValueError('Missing database execution inventory')
    features, results = [], []
    for key, tests in snapshot['clients'].items():
        title, _, path, _ = inventory.SOURCES[key]
        supported = {name for name, entry in clients[key]['functions'].items() if entry['status'] == 'pass'}
        cases = {name: [] for name, _ in data[key]['functions']}
        module, fixtures = inventory.FIXTURES[key]
        expected = {f'modules/{module}/tests/{name}.c' for name in fixtures}
        if tests.keys() != expected:
            raise ValueError(f'Unexpected execution fixtures for {title}')
        for fixture, trace in tests.items():
            source = (ROOT / fixture).resolve()
            if (not source.is_relative_to(ROOT / 'modules') or not source.is_file() or
                    sha256(source.read_bytes()).hexdigest() != trace['sha256']):
                raise ValueError(f'Rerun database calls.py after changes to {fixture}')
            if not trace['calls'] or not set(trace['calls']) <= supported:
                raise ValueError(f'Invalid execution evidence for {fixture}')
            for name in trace['calls']:
                case = f'{key}/{source.stem}/{name}'
                cases[name].append(case)
                detail = f'{fixture} called {name}() from a saved ZX image and exited successfully.'
                if trace['native']:
                    detail += (' The same program printed the same text with '
                               + ('the native build of the client.' if module == 'mysql' else 'the native C library.'))
                if fixture == 'modules/duckdb/tests/result_errors.c':
                    detail = (f'{fixture} checked {name}() on ZX for rejected, interrupted or destroyed results. '
                              'The other DuckDB programs read successful queries.')
                results.append(dict(id=case, status='pass', detail=detail))
        owner, repo, rest = path.split('/', 2)
        url = f'https://github.com/{owner}/{repo}/blob/{rest}'
        for name, ids in cases.items():
            feature = dict(id=f'{key}/{name}', name=name + '()', url=url, category=title,
                           cases=ids, status='pass' if ids else 'untested')
            excluded = inventory.NOT_APPLICABLE.get(key, {})
            if name in excluded:
                feature['reason'] = excluded[name]
            features.append(feature)
    return dict(features=features, results=results, utc=snapshot['utc'])


def exclusions(keys):
    """List the functions that have nothing to run here, grouped by reason."""
    reasons = {}
    for key in keys:
        for name, reason in inventory.NOT_APPLICABLE.get(key, {}).items():
            reasons.setdefault((inventory.SOURCES[key][0], reason), []).append(name)
    if not reasons:
        return ''
    rows = ''.join(f'<tr><th scope="row">{escape(title)}</th><td data-label="Functions">'
                   f'{", ".join(f"<code>{escape(name)}</code>" for name in names)}</td>'
                   f'<td data-label="Reason">{escape(reason)}</td></tr>'
                   for (title, reason), names in reasons.items())
    return ('<h2>Untested because they cannot apply</h2><div class="table-wrap"><table class="inventory"><thead><tr>'
            '<th scope="col">Library</th><th scope="col">Functions</th><th scope="col">Reason</th></tr></thead>'
            f'<tbody>{rows}</tbody></table></div>\n      ')


def refresh(site, catalog):
    data = json.loads((DATA / 'inventory.json').read_bytes())
    clients = json.loads((DATA / 'client.json').read_bytes())
    if data.keys() != inventory.SOURCES.keys() or clients.keys() != data.keys():
        raise ValueError('Database inventory mismatch')
    # Verify all evidence before writing pages, so stale inputs cannot leave
    # new build scores alongside old client results.
    calls = json.loads((DATA / 'calls.json').read_bytes())
    execution = execution_suite(data, clients, calls)
    site_assembly.validate(execution)
    suite = sqlite()
    site_assembly.report(site, catalog, 'sqlite', suite, 'Databases', 'SQLite', 'Linux ZX adapter and SQL', suite['url'],
        'Each row measures a Ziran database method, the C statement provider, a SQL statement or expression, a named function, a pragma or a selected virtual table. '
        'Overloads share a row. An unavailable optional extension can fail a query. Results apply to this Linux build.',
        'python3 tests/coverage/databases/sqlite/run.py\npython3 -B scripts/site_databases.py',
        related=[('Extended SQL checks', '/coverage/sqlite-extensions'), ('C API builds', '/coverage/sqlite-c')])
    extended = sqlite(extended=True)
    base = [row['id'] for row in suite['features']]
    if base != [row['id'] for row in extended['features'][:len(base)]]:
        raise ValueError('The extended SQLite run must include every standard probe')
    site_assembly.report(site, catalog, 'sqlite-extensions', extended, 'Databases',
        'SQLite with extensions', 'Linux ZX adapter with full-text search and spatial indexes', extended['url'],
        'The SQLite module builds this Linux library from pinned source. It runs the same SQL checks as the '
        'standard Linux report and adds queries for full-text search, R-Tree and Geopoly. '
        'The totals overlap. Other SQLite installations may enable different extensions.',
        'python3 -B modules/sqlite/build-linux.py\npython3 -B tests/coverage/databases/sqlite/run.py --extensions\n'
        'python3 -B scripts/site_databases.py',
        related=[('Standard SQL checks', '/coverage/sqlite'), ('C API builds', '/coverage/sqlite-c')])
    builds = []
    for key, (title, release, path, digest) in inventory.SOURCES.items():
        row = data[key]
        if row['sha256'] != digest:
            raise ValueError(f'Unexpected source for {key}')
        owner, repo, rest = path.split('/', 2)
        url = f'https://github.com/{owner}/{repo}/blob/{rest}'
        if key == 'sqlite-c':
            url = 'https://sqlite.org/c3ref/funclist.html'
        client = clients[key]
        suite = client_suite(key, row, client, url)
        note = (f'This report checks whether a ZX application can include <{client["header"]}> and link each '
                f'function in the list of {release}. It does not execute calls or verify their signatures.')
        if inventory.FIXTURES[key][0] == 'mysql':
            note += ' The functions belong to Ziran’s own client, not to a library of MySQL or MariaDB.'
        if client['diagnostic']:
            note += (f' The SDK could not find <{client["header"]}>. All {len(row["functions"])} entries fail '
                     'this shared prerequisite. Individual symbols remain untested.')
        builds.append((title + ' builds', '/coverage/' + key))
        observed = sum(f['status'] == 'pass' for f in execution['features'] if f['category'] == title)
        query = urlencode({'category': title})
        related = [(f'{observed} of {len(row["functions"])} called on ZX',
                    f'/coverage/database-calls?{query}#database-calls-features')]
        if key == 'sqlite-c':
            related.extend([('Standard SQL checks', '/coverage/sqlite'),
                            ('Extended SQL checks', '/coverage/sqlite-extensions')])
        site_assembly.report(site, catalog, key, suite, 'Databases', title, 'C API build checks', url, note,
            'python3 tests/coverage/databases/inventory.py\npython3 tests/coverage/databases/client.py\n'
            'python3 -B modules/sqlite/build-linux.py\npython3 -B modules/duckdb/build-linux.py\n'
            'python3 -B modules/libpq/build-linux.py --server\npython3 -B modules/mysql/tests/download.py\n'
            'python3 -B tests/coverage/databases/calls.py\n'
            'python3 -B scripts/site_databases.py', related=related, details=exclusions([key]))

    site_assembly.report(site, catalog, 'database-calls', execution, 'Databases', 'Database client calls',
        'C functions exercised on ZX', 'https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/databases',
        'SQLite calls use the extended Linux build with column metadata. '
        'DuckDB result readers on ZX cover error handling and cleanup. Successful SQL queries use the native provider. '
        'PostgreSQL programs use a private server with TLS and Kerberos. '
        'MySQL and MariaDB programs use Ziran’s own client and private servers with TLS. '
        'A pass means a test client directly called this function and exited successfully. '
        'Functions without a recorded call are untested here, including unavailable functions. '
        'The table below names the functions that cannot apply to this library or to ZX, with the reason. '
        'See each database’s build report for missing symbols. These tests do not establish full API or server compatibility.',
        'python3 -B modules/sqlite/build-linux.py\npython3 -B modules/duckdb/build-linux.py\n'
        'python3 -B modules/libpq/build-linux.py --server\npython3 -B modules/mysql/tests/download.py\n'
        'python3 -B tests/coverage/databases/client.py\npython3 -B tests/coverage/databases/calls.py\n'
        'python3 -B scripts/site_databases.py', related=builds, details=exclusions(inventory.SOURCES))


if __name__ == '__main__':
    import site_coverage as site
    cards = site.saved_cards()
    refresh(site, cards)
    site.format_catalog(cards, list(TAGS))
