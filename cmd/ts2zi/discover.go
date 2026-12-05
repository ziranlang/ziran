package main

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"slices"
	"strconv"
	"strings"
	"sync"

	"github.com/microsoft/TypeScript/tsc/internal/bundled"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/core"
	"github.com/microsoft/TypeScript/tsc/internal/module"
	"github.com/microsoft/TypeScript/tsc/internal/tsoptions"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
	"github.com/microsoft/TypeScript/tsc/internal/vfs"
)

type discoveredImport struct {
	source tspath.RootedFilePath
	name   string
}

// Empty paths denote an observed whole namespace. An empty list denotes a
// side-effect-only edge; neither case is inferred from projection failures.
type nativeView struct {
	Target  string   `json:"target"`
	Symbols []string `json:"symbols"`
}

type nativeDiscoveryHost struct {
	resolve func(key discoveredImport, root string) (string, error)
	project func(root string, native []string, views []byte, output, sourceMap string) (nativeProjection, error)
	write   func(path, text string) error
}

type nativeProjection struct {
	manifest string
	required string
}

type nativeProjectionSession struct {
	context bool
	fs      vfs.FS
	host    nativeDiscoveryHost
	config  string
	globals string
	output  string
	next    int
	active  map[string]bool
	modules map[string]moduleOutput
	seeded  map[discoveredImport]tspath.RootedFilePath
}

type nativeDiscovery struct {
	host    nativeDiscoveryHost
	root    string
	mu      sync.Mutex
	targets map[discoveredImport]tspath.RootedFilePath
	seeded  map[discoveredImport]tspath.RootedFilePath
}

type discoveryResolver struct {
	module.Resolver
	*nativeDiscovery
	caseSensitivity tspath.CaseSensitivity
}

func (discovery discoveryResolver) ResolveModuleName(name string, source tspath.RootedFilePath, mode core.ResolutionMode, reference module.ResolvedProjectReference) (*module.ResolvedModule, []module.DiagAndArgs, error) {
	resolved, diagnostics, err := discovery.Resolver.ResolveModuleName(name, source, mode, reference)
	if err != nil || resolved.IsResolved() || source.IsDeclarationFile() {
		return resolved, diagnostics, err
	}
	key := discoveredImport{source, name}
	target, err := discovery.findTarget(key)
	if err != nil || target == "" {
		return resolved, diagnostics, err
	}
	if nativeSource(target.AsString()) {
		return resolved, diagnostics, nil
	}
	return resolvedImport(target, discovery.caseSensitivity), nil, nil
}

func (discovery *nativeDiscovery) findTarget(key discoveredImport) (tspath.RootedFilePath, error) {
	discovery.mu.Lock()
	defer discovery.mu.Unlock()
	if target, found := discovery.seeded[key]; found {
		return target, nil
	}
	if target, found := discovery.targets[key]; found {
		return target, nil
	}
	path, err := discovery.host.resolve(key, discovery.root)
	if err != nil {
		return "", err
	}
	if path == "" {
		discovery.targets[key] = ""
		return "", nil
	}
	if !filepath.IsAbs(path) || strings.ContainsAny(path, "\r\n") {
		return "", frontendError{code: "ts2zi.native.resolve", message: "expected a canonical source path for " + key.name}
	}
	target := tspath.ToRootedFilePath(filepath.ToSlash(path), "")
	discovery.targets[key] = target
	return target, nil
}

func nativeSource(path string) bool {
	switch filepath.Ext(path) {
	case ".zi", ".zir":
		return true
	}
	return false
}

func discoverNativeAPI(ctx context.Context, fs vfs.FS, config, root string, sources []string, output, globals string, modules map[string]string, host nativeDiscoveryHost, seeded map[discoveredImport]tspath.RootedFilePath, nativeContext bool) (string, nativeImportTable, []string, error) {
	session := &nativeProjectionSession{
		fs: fs, host: host, config: config, globals: globals, output: output, seeded: seeded, context: nativeContext,
		active: make(map[string]bool), modules: make(map[string]moduleOutput),
	}
	return session.discover(ctx, root, sources, modules)
}

func (session *nativeProjectionSession) discover(ctx context.Context, root string, sources []string, modules map[string]string) (string, nativeImportTable, []string, error) {
	fs := bundled.WrapFS(session.fs)
	parsed, err := projectConfig(fs, session.config, root, sources, session.context)
	if err != nil {
		return "", nil, nil, err
	}
	// Match the final checker: authored tsconfigs select authored roots, while
	// injected prelude implementations remain checked compilation inputs.
	// Their native imports need the same per-symbol discovery as authored code.
	injected := preludeInjectedSources(sources)
	files := slices.Clone(parsed.FileNames())
	for _, source := range sources {
		if !injected[source] {
			continue
		}
		path := tspath.ToRootedFilePath(filepath.ToSlash(source), "")
		if !slices.Contains(files, path) {
			files = append(files, path)
		}
	}
	if len(files) != len(parsed.FileNames()) {
		parsed = parsed.WithFileNames(files)
	}
	root = parsed.BaseDirectory().AsString()
	discovery := &nativeDiscovery{host: session.host, root: root, targets: make(map[discoveredImport]tspath.RootedFilePath), seeded: session.seeded}
	for {
		probe, err := discovery.probe(ctx, fs, parsed)
		if err != nil {
			return "", nil, nil, err
		}
		views := discovery.symbolViews(ctx, probe)
		globals, imports, nativeRoots, err := session.project(ctx, discovery, modules, views)
		if err != nil {
			return "", nil, nil, err
		}
		checked := make(map[tspath.RootedFilePath]bool)
		for _, file := range parsed.FileNames() {
			checked[file] = true
		}
		for _, file := range probe.GetSourceFiles() {
			checked[file.FileName()] = true
		}
		var additional []tspath.RootedFilePath
		for _, root := range nativeRoots {
			if !checked[root] {
				additional = append(additional, root)
				checked[root] = true
			}
		}
		if len(additional) == 0 {
			return globals, imports, sources, nil
		}
		files := append(slices.Clone(parsed.FileNames()), additional...)
		parsed = parsed.WithFileNames(files)
		sources = make([]string, 0, len(files))
		for _, file := range files {
			sources = append(sources, file.AsString())
		}
	}
}

func (discovery *nativeDiscovery) probe(ctx context.Context, fs vfs.FS, parsed *tsoptions.ParsedCommandLine) (*compiler.Program, error) {
	probe, err := compiler.NewProgram(ctx, compiler.ProgramOptions{
		ProgramConfig: compiler.ProgramConfig{Config: parsed},
		ProgramHosts:  compiler.ProgramHosts{Host: compiler.NewCompilerHost(fs, bundled.LibPath(), nil, nil, nil)},
		CreateModuleResolver: func(options module.ResolverOptions) module.Resolver {
			return discoveryResolver{Resolver: module.NewResolver(options), nativeDiscovery: discovery, caseSensitivity: fs.CaseSensitivity()}
		},
	})
	if err != nil {
		return nil, err
	}
	if err = tsgoErrors(probe.GetSyntacticDiagnostics(ctx, nil), nil); err != nil {
		return nil, err
	}
	return probe, nil
}

func (session *nativeProjectionSession) project(ctx context.Context, discovery *nativeDiscovery, modules map[string]string, views map[string]map[string]*nativeView) (string, nativeImportTable, []tspath.RootedFilePath, error) {
	var native []string
	for _, target := range discovery.seeded {
		if nativeSource(target.AsString()) {
			native = append(native, target.AsString())
		}
	}
	for _, target := range discovery.targets {
		if nativeSource(target.AsString()) {
			native = append(native, target.AsString())
		}
	}
	slices.Sort(native)
	native = slices.Compact(native)
	if len(native) == 0 {
		return "", discovery.imports(), nil, nil
	}
	encoded, err := json.Marshal(views)
	if err != nil {
		return "", nil, nil, err
	}
	manifest, err := session.projectDeclarations(ctx, discovery.root, native, encoded)
	if err != nil {
		return "", nil, nil, err
	}
	clear(modules)
	globals, imports, nativeRoots, err := readNativeAPI(session.fs, manifest, modules)
	if err != nil {
		return "", nil, nil, err
	}
	for source, bindings := range discovery.imports() {
		if imports[source] == nil {
			imports[source] = bindings
			continue
		}
		for name, target := range bindings {
			imports[source][name] = target
		}
	}
	return globals, imports, nativeRoots, nil
}

func (session *nativeProjectionSession) projectDeclarations(ctx context.Context, root string, native []string, views []byte) (string, error) {
	for {
		session.next++
		output := filepath.Join(session.output, "projection", strconv.Itoa(session.next))
		sourceMap, err := session.writeSourceMap()
		if err != nil {
			return "", err
		}
		projected, err := session.host.project(root, native, views, output, sourceMap)
		if err != nil || projected.manifest != "" {
			return projected.manifest, err
		}
		required := strings.Split(strings.TrimSuffix(projected.required, "\n"), "\n")
		slices.Sort(required)
		progress := false
		for _, source := range slices.Compact(required) {
			if !filepath.IsAbs(source) || filepath.Clean(source) != source || strings.ContainsRune(source, '\r') || !isTypeScriptPath(source) {
				return "", frontendError{code: "ts2zi.native.projection", message: fmt.Sprintf("invalid required TypeScript source %q", source)}
			}
			if _, staged := session.modules[source]; staged {
				continue
			}
			if err := session.convertStorageDependency(ctx, root, source); err != nil {
				return "", err
			}
			progress = true
		}
		if !progress {
			return "", frontendError{code: "ts2zi.native.projection", message: "checked TypeScript storage types could not be loaded: " + strings.Join(required, ", ")}
		}
	}
}

func isTypeScriptPath(path string) bool {
	switch filepath.Ext(path) {
	case ".ts", ".tsx", ".mts", ".cts":
		return true
	}
	return false
}

func (session *nativeProjectionSession) writeSourceMap() (string, error) {
	if len(session.modules) == 0 {
		return "", nil
	}
	modules := make([]moduleOutput, 0, len(session.modules))
	for _, module := range session.modules {
		modules = append(modules, module)
	}
	slices.SortFunc(modules, func(left, right moduleOutput) int { return strings.Compare(left.Source, right.Source) })
	path := filepath.Join(session.output, "projection-sources.map")
	return path, session.host.write(path, encodeSourceMap(modules))
}

func (session *nativeProjectionSession) convertStorageDependency(ctx context.Context, root, source string) error {
	if session.active[source] {
		return frontendError{code: "ts2zi.native.projection_cycle", message: "cyclic storage dependency on " + source}
	}
	session.active[source] = true
	defer delete(session.active, source)

	nativeModules := make(map[string]string)
	globals, imports, sources, err := session.discover(ctx, root, []string{source}, nativeModules)
	if err != nil {
		return err
	}
	if globals == "" {
		globals = session.globals
	}
	modules, err := convertModules(ctx, session.fs, session.config, root, sources, globals, imports, nativeModules, []tspath.RootedFilePath{}, session.context)
	if err != nil {
		return err
	}
	session.next++
	directory := filepath.Join("projection-sources", strconv.Itoa(session.next))
	for _, module := range modules {
		if _, staged := session.modules[module.Source]; staged {
			continue
		}
		module.Path = filepath.Join(directory, module.Path)
		for index := range module.companions {
			module.companions[index].Path = filepath.Join(directory, module.companions[index].Path)
		}
		for _, source := range append([]moduleOutput{module}, module.companions...) {
			if err := session.host.write(filepath.Join(session.output, source.Path), source.text); err != nil {
				return err
			}
		}
		session.modules[module.Source] = module
	}
	if _, staged := session.modules[source]; !staged {
		return frontendError{code: "ts2zi.native.projection", message: "missing checked TypeScript module " + source}
	}
	return nil
}

func (discovery *nativeDiscovery) imports() nativeImportTable {
	imports := make(nativeImportTable)
	for key, target := range discovery.seeded {
		if target == "" || nativeSource(target.AsString()) {
			continue
		}
		entries := imports[key.source]
		if entries == nil {
			entries = make(map[string]tspath.RootedFilePath)
			imports[key.source] = entries
		}
		entries[key.name] = target
	}
	for key, target := range discovery.targets {
		if target == "" || nativeSource(target.AsString()) {
			continue
		}
		entries := imports[key.source]
		if entries == nil {
			entries = make(map[string]tspath.RootedFilePath)
			imports[key.source] = entries
		}
		entries[key.name] = target
	}
	return imports
}

func cliNativeDiscovery(ctx context.Context, tool string, options nativeOptions) nativeDiscoveryHost {
	write := func(path, text string) error {
		if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
			return err
		}
		return os.WriteFile(path, []byte(text), 0600)
	}
	return nativeDiscoveryHost{
		write: write,
		resolve: func(key discoveredImport, root string) (string, error) {
			args := []string{"--resolve-ts-import", key.source.AsString(), key.name, root}
			args = append(args, options.modulePaths...)
			command := exec.CommandContext(ctx, tool, args...)
			command.Env = options.environment()
			var stderr bytes.Buffer
			command.Stderr = &stderr
			output, err := command.Output()
			if err != nil {
				var status *exec.ExitError
				if errors.As(err, &status) && status.ExitCode() == 3 {
					return "", nil
				}
				return "", frontendError{code: "ts2zi.native.resolve", message: fmt.Sprintf("%s importing %q: %v %s", key.source.AsString(), key.name, err, strings.TrimSpace(stderr.String()))}
			}
			return strings.TrimSuffix(string(output), "\n"), nil
		},
		project: func(root string, native []string, views []byte, output, sourceMap string) (nativeProjection, error) {
			input := filepath.Join(output, "views.json")
			if err := write(input, string(views)); err != nil {
				return nativeProjection{}, err
			}
			projection := filepath.Join(output, "api")
			request := filepath.Join(output, "storage-types")
			args := []string{"--typescript", "--typescript-views", input, "--typescript-type-request", request, "--out", projection, "--root", root}
			if sourceMap != "" {
				args = append(args, "--typescript-sources", sourceMap)
			}
			command := exec.CommandContext(ctx, tool, append(options.arguments(args, false), native...)...)
			command.Env = options.environment()
			result, err := command.CombinedOutput()
			if err == nil {
				return nativeProjection{manifest: filepath.Join(projection, "manifest.json")}, nil
			}
			var status *exec.ExitError
			if errors.As(err, &status) && status.ExitCode() == 1 {
				required, readErr := os.ReadFile(request)
				if readErr != nil && !errors.Is(readErr, os.ErrNotExist) {
					return nativeProjection{}, readErr
				}
				if len(required) != 0 {
					return nativeProjection{required: string(required)}, nil
				}
			}
			message := strings.TrimSpace(string(result))
			if message == "" {
				message = err.Error()
			}
			return nativeProjection{}, frontendError{code: "ts2zi.native.projection", message: message}
		},
	}
}
