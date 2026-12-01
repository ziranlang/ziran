package main

import (
	"encoding/json"
	"fmt"
	"path/filepath"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/core"
	"github.com/microsoft/TypeScript/tsc/internal/module"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
	"github.com/microsoft/TypeScript/tsc/internal/vfs"
)

type nativeImportTable map[tspath.RootedFilePath]map[string]tspath.RootedFilePath

type nativeModuleResolver struct {
	module.Resolver
	imports         nativeImportTable
	caseSensitivity tspath.CaseSensitivity
}

func (resolver nativeModuleResolver) ResolveModuleName(name string, source tspath.RootedFilePath, mode core.ResolutionMode, reference module.ResolvedProjectReference) (*module.ResolvedModule, []module.DiagAndArgs, error) {
	if path := resolver.imports[source][name]; path != "" {
		return resolvedImport(path, resolver.caseSensitivity), nil, nil
	}
	return resolver.Resolver.ResolveModuleName(name, source, mode, reference)
}

func resolvedImport(path tspath.RootedFilePath, caseSensitivity tspath.CaseSensitivity) *module.ResolvedModule {
	extension := tspath.GetAnyExtensionFromPath(path.AsString(), []string{tspath.ExtensionDts, tspath.ExtensionTs, tspath.ExtensionTsx, tspath.ExtensionMts, tspath.ExtensionCts}, caseSensitivity)
	return &module.ResolvedModule{
		ResolvedFileName: path, ResolvedPath: caseSensitivity.PathKey(path.AsPath()),
		Extension: extension, IsCustomResolution: true,
	}
}

func readNativeAPI(fs vfs.FS, path string, modules map[string]string) (string, nativeImportTable, []tspath.RootedFilePath, error) {
	fail := func(message string) (string, nativeImportTable, []tspath.RootedFilePath, error) {
		return "", nil, nil, frontendError{code: "ts2zi.native.api", message: message}
	}
	absolute, err := filepath.Abs(path)
	if err != nil {
		return fail(err.Error())
	}
	contents, ok := fs.ReadFile(tspath.ToRootedFilePath(filepath.ToSlash(absolute), ""))
	if !ok {
		return fail("cannot read " + path)
	}
	var api struct {
		Version      int      `json:"schema_version"`
		Globals      []string `json:"globals"`
		Declarations []struct {
			Module      string `json:"module"`
			Source      string `json:"source"`
			Declaration string `json:"declaration"`
		} `json:"declarations"`
		Resolutions []struct {
			Source  string            `json:"source"`
			Imports map[string]string `json:"imports"`
		} `json:"resolutions"`
	}
	if err := json.Unmarshal([]byte(contents), &api); err != nil {
		return fail(err.Error())
	}
	if api.Version != 1 || len(api.Globals) != 1 || len(api.Declarations) == 0 {
		return fail("expected a checked TypeScript declaration manifest from ziran api --typescript")
	}
	directory, err := filepath.Abs(filepath.Dir(path))
	if err != nil {
		return fail(err.Error())
	}
	root := tspath.ToRootedDirectoryPath(filepath.ToSlash(directory), "")
	declarations := make(map[string]tspath.RootedFilePath, len(api.Declarations))
	var typescriptSources, nativeDeclarations []tspath.RootedFilePath
	authoredResolution := make(map[string]tspath.RootedFilePath)
	for _, entry := range api.Declarations {
		if entry.Module == "" || !filepath.IsAbs(entry.Source) || !filepath.IsLocal(entry.Declaration) || !strings.HasSuffix(entry.Declaration, ".d.ts") {
			return fail("invalid projected declaration: " + entry.Declaration)
		}
		if _, present := declarations[entry.Declaration]; present {
			return fail("duplicate projected declaration: " + entry.Declaration)
		}
		switch filepath.Ext(entry.Source) {
		case ".zi", ".zir":
			absolute := tspath.ToRootedFilePath(entry.Declaration, root)
			modules[absolute.AsString()] = entry.Module
			declarations[entry.Declaration] = absolute
			nativeDeclarations = append(nativeDeclarations, absolute)
		case ".ts", ".tsx", ".mts", ".cts":
			source := tspath.ToRootedFilePath(filepath.ToSlash(entry.Source), "")
			declarations[entry.Declaration] = source
			typescriptSources = append(typescriptSources, source)
			authoredResolution["./"+strings.TrimSuffix(entry.Declaration, ".d.ts")] = source
		default:
			return fail("unsupported projected source: " + entry.Source)
		}
	}
	importTable := make(nativeImportTable, len(api.Resolutions))
	for _, input := range api.Resolutions {
		if !filepath.IsAbs(input.Source) {
			return fail("authored import path must be absolute: " + input.Source)
		}
		source := tspath.ToRootedFilePath(filepath.ToSlash(input.Source), "")
		if importTable[source] != nil {
			return fail("duplicate authored import path: " + input.Source)
		}
		entries := make(map[string]tspath.RootedFilePath, len(input.Imports))
		for name, output := range input.Imports {
			target, present := declarations[output]
			if !present {
				return fail(fmt.Sprintf("%s imports an unlisted declaration for %q", input.Source, name))
			}
			entries[name] = target
		}
		importTable[source] = entries
	}
	if len(authoredResolution) > 0 {
		for _, source := range nativeDeclarations {
			if importTable[source] != nil {
				return fail("authored imports collide with a projected declaration: " + source.AsString())
			}
			importTable[source] = authoredResolution
		}
	}
	if !filepath.IsLocal(api.Globals[0]) || !strings.HasSuffix(api.Globals[0], ".d.ts") {
		return fail("invalid checked native language declarations")
	}
	return tspath.ToRootedFilePath(api.Globals[0], root).AsString(), importTable, typescriptSources, nil
}
