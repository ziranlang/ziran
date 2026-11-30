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

type nativeDiscoveryHost struct {
	resolve func(key discoveredImport, root string) (string, error)
	project func(root string, native []string, views []byte, output string) (string, error)
}

type nativeDiscovery struct {
	host    nativeDiscoveryHost
	root    string
	mu      sync.Mutex
	targets map[discoveredImport]tspath.RootedFilePath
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

func discoverNativeAPI(ctx context.Context, baseFS vfs.FS, config, root string, sources []string, output string, modules map[string]string, host nativeDiscoveryHost) (string, nativeImportTable, []string, error) {
	fs := bundled.WrapFS(baseFS)
	parsed, err := projectConfig(fs, config, root, sources)
	if err != nil {
		return "", nil, nil, err
	}
	root = parsed.BaseDirectory().AsString()
	discovery := &nativeDiscovery{host: host, root: root, targets: make(map[discoveredImport]tspath.RootedFilePath)}
	for {
		probe, err := discovery.probe(ctx, fs, parsed)
		if err != nil {
			return "", nil, nil, err
		}
		globals, imports, nativeRoots, err := discovery.project(baseFS, output, modules)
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

func (discovery *nativeDiscovery) project(fs vfs.FS, output string, modules map[string]string) (string, nativeImportTable, []tspath.RootedFilePath, error) {
	var native []string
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
	views := make(map[string]map[string]string)
	for key, target := range discovery.targets {
		if !nativeSource(target.AsString()) {
			continue
		}
		entries := views[key.source.AsString()]
		if entries == nil {
			entries = make(map[string]string)
			views[key.source.AsString()] = entries
		}
		entries[key.name] = target.AsString()
	}
	encoded, err := json.Marshal(views)
	if err != nil {
		return "", nil, nil, err
	}
	manifest, err := discovery.host.project(discovery.root, native, encoded, output)
	if err != nil {
		return "", nil, nil, err
	}
	clear(modules)
	globals, imports, nativeRoots, err := readNativeAPI(fs, manifest, modules)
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

func (discovery *nativeDiscovery) imports() nativeImportTable {
	imports := make(nativeImportTable)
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
	return nativeDiscoveryHost{
		resolve: func(key discoveredImport, root string) (string, error) {
			args := []string{"--resolve-ts-import", key.source.AsString(), key.name, root}
			args = append(args, options.modulePaths...)
			command := exec.CommandContext(ctx, tool, args...)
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
		project: func(root string, native []string, views []byte, output string) (string, error) {
			input := filepath.Join(output, "views.json")
			if err := os.WriteFile(input, views, 0600); err != nil {
				return "", err
			}
			projection := filepath.Join(output, "api")
			args := options.arguments([]string{"--typescript", "--typescript-views", input, "--out", projection, "--root", root}, false)
			command := exec.CommandContext(ctx, tool, append(args, native...)...)
			result, err := command.CombinedOutput()
			if err != nil {
				return "", frontendError{code: "ts2zi.native.projection", message: strings.TrimSpace(string(result))}
			}
			return filepath.Join(projection, "manifest.json"), nil
		},
	}
}
