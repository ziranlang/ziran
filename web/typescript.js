{
  let typeScriptRuntime;
  let nextWorkspace = 0;
  let builds = Promise.resolve();
  const call = (name, ...args) => Module.ccall(name, 'number', args.map(() => 'string'), args);

  async function loadTypeScript() {
    const script = locateFile('ts2zi-wasm-exec.js');
    const binary = locateFile('ts2zi.wasm.gz');
    const node = typeof process === 'object' && Boolean(process.versions?.node);
    let compressed;
    if (node) {
      require(script);
      compressed = new Blob([await require('node:fs/promises').readFile(binary)]).stream();
    } else {
      importScripts(script);
      const response = await fetch(binary);
      if (!response.ok) throw new Error(`TypeScript WebAssembly download failed (${response.status})`);
      compressed = response.body;
    }
    const go = new globalThis.Go();
    const wasm = new Response(compressed.pipeThrough(new DecompressionStream('gzip')),
      {headers: {'Content-Type': 'application/wasm'}});
    const {instance} = await WebAssembly.instantiateStreaming(wasm, go.importObject);
    return new Promise((resolve, reject) => {
      globalThis.ziranTypeScriptReady = resolve;
      go.exit = status => reject(new Error(`TypeScript WebAssembly exited (${status})`));
      try {
        go.run(instance).catch(reject);
      } finally {
        delete globalThis.ziranTypeScriptReady;
      }
    });
  }

  function typeScriptBridge(search, workspace) {
    const fs = Module.FS;
    const stat = path => {
      try { return fs.stat(path); }
      catch (error) { if (error instanceof fs.ErrnoError) return null; throw error; }
    };
    const kind = path => {
      const entry = stat(path);
      if (!entry) return 0;
      if (fs.isFile(entry.mode)) return 1;
      return fs.isDir(entry.mode) ? 2 : 0;
    };
    const readFile = path => kind(path) === 1 ? fs.readFile(path, {encoding: 'utf8'}) : null;
    const writeFile = (path, text) => {
      try {
        fs.mkdirTree(path.slice(0, path.lastIndexOf('/')));
        fs.writeFile(path, text);
        return true;
      } catch (error) {
        if (error instanceof fs.ErrnoError) return false;
        throw error;
      }
    };
    return {
      kind, readFile, writeFile,
      stat(path) {
        const entry = stat(path);
        return entry && {size: entry.size, modified: entry.mtime.getTime(), directory: fs.isDir(entry.mode)};
      },
      entries(path) {
        const files = [];
        const directories = [];
        if (kind(path) === 2) {
          for (const name of fs.readdir(path).sort()) {
            if (name === '.' || name === '..') continue;
            const type = kind(`${path}/${name}`);
            if (type === 1) files.push(name);
            if (type === 2) directories.push(name);
          }
        }
        return [files, directories];
      },
      realpath(path) {
        try { return fs.lookupPath(path, {follow: true}).path; }
        catch (error) { if (error instanceof fs.ErrnoError) return null; throw error; }
      },
      resolve(source, name, root) {
        const output = `${workspace}/resolve`;
        const status = call('BrowserTypeScriptResolve', source, name, root, search, output);
        if (status === 3) return {};
        if (status !== 0) return {error: `${source} importing ${JSON.stringify(name)}`};
        return {path: readFile(output)};
      },
      project(root, sources, views, output, sourceMap) {
        const viewsPath = `${output}/views.json`;
        const projection = `${output}/api`;
        const request = `${output}/storage-types`;
        if (!writeFile(viewsPath, views)) return {error: `could not write ${viewsPath}`};
        const diagnostics = [];
        const report = err;
        let status;
        err = line => diagnostics.push(line);
        try {
          status = call('BrowserTypeScriptProject', root, search, sources, viewsPath, projection, sourceMap, request);
        } finally {
          err = report;
        }
        if (status === 0) return {path: `${projection}/manifest.json`};
        const required = readFile(request);
        if (required) return {required};
        return {error: diagnostics.join('\n') || `could not project checked declarations for ${sources.split('\n').join(', ')}`};
      },
    };
  }

  function formatCompilerDiagnostics(run) {
    const report = err;
    err = line => {
      let diagnostic;
      try { diagnostic = JSON.parse(line); }
      catch { report(line); return; }
      if (typeof diagnostic?.path !== 'string' || typeof diagnostic?.message !== 'string') {
        report(line);
        return;
      }
      const {path, line: row, column, code, message} = diagnostic;
      report(`${path}:${row}:${column}: ${code}: ${message}`);
    };
    try {
      return run();
    } finally {
      err = report;
    }
  }

  async function withConvertedSources(root, search, inputs, project, entries, run) {
    const fs = Module.FS;
    const clean = path => {
      for (const name of fs.readdir(path)) {
        if (name === '.' || name === '..') continue;
        const child = `${path}/${name}`;
        if (fs.isDir(fs.lstat(child).mode)) clean(child);
        else fs.unlink(child);
      }
      fs.rmdir(path);
    };
    let workspace;
    try {
      do { workspace = `/tmp/ziran-ts2zi-${++nextWorkspace}`; } while (fs.analyzePath(workspace).exists);
      fs.mkdir(workspace);
      const found = `${workspace}/sources`;
      if (call('BrowserTypeScriptInputs', root, search, inputs, found) !== 0) return 1;
      const sources = fs.readFile(found, {encoding: 'utf8'}).split('\n').filter(Boolean);
      if (sources.length === 0) return run();
      const globals = `${workspace}/native.d.ts`;
      if (call('BrowserTypeScriptGlobals', globals) !== 0) return 1;
      const canonicalProject = project ? fs.lookupPath(project, {follow: true}).path : '';
      const canonicalRoot = fs.lookupPath(root, {follow: true}).path;
      typeScriptRuntime ??= loadTypeScript().catch(error => {
        typeScriptRuntime = undefined;
        throw error;
      });
      const convert = await typeScriptRuntime;
      const result = convert(typeScriptBridge(search, workspace), JSON.stringify({
        root: canonicalRoot, sources, globals, entries, project: canonicalProject, output: `${workspace}/converted`,
      }));
      if (result.error) {
        err(result.error);
        return 1;
      }
      return formatCompilerDiagnostics(() => run(result.manifest));
    } catch (error) {
      err(`ts2zi.browser: ${error.message}`);
      return 1;
    } finally {
      if (workspace && fs.analyzePath(workspace).exists) clean(workspace);
    }
  }

  function enqueue(run) {
    const result = builds.then(run);
    builds = result.then(() => undefined, () => undefined);
    return result;
  }

  Module.buildBundle = (root, search, inputs, entryModule, entryFunction, bindings, output, project = '') => enqueue(() => {
    if (!output) return 1;
    const fs = Module.FS;
    try {
      if (fs.analyzePath(output).exists) fs.unlink(output);
    } catch (error) {
      err(`ts2zi.browser: ${error.message}`);
      return 1;
    }
    const args = [root, search, inputs, entryModule, entryFunction, bindings, output];
    return withConvertedSources(root, search, inputs, project, [`${entryModule}:${entryFunction}`], manifest => manifest
      ? call('BuildConvertedBundle', ...args, manifest)
      : call('BuildBundle', ...args));
  });

  Module.runTypeScript = () => enqueue(() => withConvertedSources('/', '/std', '/playground.tsx', '', ['playground:main', 'playground:Answer'], manifest => {
    if (manifest) return call('RunConvertedSource', manifest);
    err('ts2zi.browser: /playground.tsx did not produce a converted module');
    return 1;
  }));
}
