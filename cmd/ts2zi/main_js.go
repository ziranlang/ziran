package main

import (
	"context"
	"encoding/json"
	"fmt"
	"io/fs"
	"path/filepath"
	"strings"
	"syscall/js"
	"time"

	"github.com/microsoft/TypeScript/tsc/internal/tspath"
	"github.com/microsoft/TypeScript/tsc/internal/vfs"
)

func init() {
	browserMain = func() {
		convert := js.FuncOf(browserConvert)
		defer convert.Release()
		js.Global().Call("ziranTypeScriptReady", convert)
		select {}
	}
}

func browserConvert(this js.Value, args []js.Value) any {
	ctx := context.Background()
	filesystem := browserFS{args[0]}
	var request struct {
		Root    string
		Project string
		Output  string
		Globals string
		Entries []string
		Sources []string
	}
	if err := json.Unmarshal([]byte(args[1].String()), &request); err != nil {
		return map[string]any{"error": err.Error()}
	}
	host := nativeDiscoveryHost{
		resolve: func(key discoveredImport, root string) (string, error) {
			result := filesystem.Call("resolve", key.source.AsString(), key.name, root)
			if issue := result.Get("error"); issue.Type() == js.TypeString {
				return "", frontendError{code: "ts2zi.native.resolve", message: issue.String()}
			}
			if path := result.Get("path"); path.Type() == js.TypeString {
				return path.String(), nil
			}
			return "", nil
		},
		project: func(root string, native []string, views []byte, output, sourceMap string) (nativeProjection, error) {
			result := filesystem.Call("project", root, strings.Join(native, "\n"), string(views), output, sourceMap)
			if issue := result.Get("error"); issue.Type() == js.TypeString {
				return nativeProjection{}, frontendError{code: "ts2zi.native.projection", message: issue.String()}
			}
			if required := result.Get("required"); required.Type() == js.TypeString {
				return nativeProjection{required: required.String()}, nil
			}
			return nativeProjection{manifest: result.Get("path").String()}, nil
		},
		write: func(path, text string) error {
			if !filesystem.Call("writeFile", path, text).Bool() {
				return fmt.Errorf("ts2zi.output: cannot write %s", path)
			}
			return nil
		},
	}
	nativeModules := make(map[string]string)
	var preludeRoots []tspath.RootedFilePath
	sources := request.Sources
	var (
		globals string
		imports nativeImportTable
		err     error
	)
	if request.Globals != "" {
		base, err := preludeBase(request.Project, request.Root)
		if err != nil {
			return map[string]any{"error": err.Error()}
		}
		fs, preludeSources, roots, err := withPreludeRoots(base, filesystem, request.Sources)
		if err != nil {
			return map[string]any{"error": err.Error()}
		}
		sources, preludeRoots = preludeSources, roots
		if path, err := preludeDirectoryPath(); err == nil && path != "" {
			defer os.RemoveAll(path)
		}
		// The same seeded discovery the CLI path runs: it projects the
		// prelude's Ziran imports so the checker sees their declarations.
		globals, imports, sources, err = discoverNativeAPI(ctx, fs, request.Project, request.Root, sources, request.Output, request.Globals, nativeModules, host, preludeSeeds(preludeRoots, fs, nil))
	} else {
		globals, imports, sources, err = discoverNativeAPI(ctx, filesystem, request.Project, request.Root, request.Sources, request.Output, request.Globals, nativeModules, host, nil)
	}
	if err != nil {
		return map[string]any{"error": err.Error()}
	}
	if globals == "" {
		globals = request.Globals
	}
	modules, err := convertModules(ctx, filesystem, request.Project, request.Root, sources, globals, imports, nativeModules, preludeRoots, request.Entries...)
	if err != nil {
		return map[string]any{"error": err.Error()}
	}
	for _, module := range modules {
		if !filesystem.Call("writeFile", filepath.Join(request.Output, module.Path), module.text).Bool() {
			return map[string]any{"error": fmt.Sprintf("ts2zi.output: cannot write %s", module.Path)}
		}
	}
	if !filesystem.Call("writeFile", filepath.Join(request.Output, "sources.map"), encodeSourceMap(modules)).Bool() {
		return map[string]any{"error": "ts2zi.output: cannot write sources.map"}
	}
	return map[string]any{"manifest": filepath.Join(request.Output, "sources.map")}
}

type browserFS struct{ js.Value }

func (browserFS) CaseSensitivity() tspath.CaseSensitivity { return tspath.CaseSensitive }

func (browser browserFS) FileExists(path tspath.RootedFilePath) bool {
	return browser.Call("kind", path.AsString()).Int() == 1
}

func (browser browserFS) ReadFile(path tspath.RootedFilePath) (string, bool) {
	value := browser.Call("readFile", path.AsString())
	if value.Type() != js.TypeString {
		return "", false
	}
	return value.String(), true
}

func (browserFS) WriteFile(tspath.RootedFilePath, string) error  { return fs.ErrPermission }
func (browserFS) AppendFile(tspath.RootedFilePath, string) error { return fs.ErrPermission }
func (browserFS) Remove(tspath.RootedPath) error                 { return fs.ErrPermission }
func (browserFS) Chtimes(tspath.RootedPath, time.Time, time.Time) error {
	return fs.ErrPermission
}

func (browser browserFS) DirectoryExists(path tspath.RootedDirectoryPath) bool {
	return browser.Call("kind", path.AsString()).Int() == 2
}

func browserStrings(values js.Value) []string {
	items := make([]string, values.Length())
	for index := range items {
		items[index] = values.Index(index).String()
	}
	return items
}

func (browser browserFS) GetAccessibleEntries(path tspath.RootedDirectoryPath) vfs.Entries {
	entries := browser.Call("entries", path.AsString())
	return vfs.Entries{Files: browserStrings(entries.Index(0)), Directories: browserStrings(entries.Index(1))}
}

func (browser browserFS) Stat(path tspath.RootedPath) vfs.FileInfo {
	stat := browser.Call("stat", path.AsString())
	if stat.Type() != js.TypeObject {
		return nil
	}
	return browserInfo{
		name: filepath.Base(path.AsString()), size: int64(stat.Get("size").Float()),
		modified: time.UnixMilli(int64(stat.Get("modified").Float())), dir: stat.Get("directory").Bool(),
	}
}

func (browser browserFS) Realpath(path tspath.RootedPath) tspath.RootedPath {
	result := browser.Call("realpath", path.AsString())
	if result.Type() != js.TypeString {
		return path
	}
	return tspath.RootedPathFromAbsolute(result.String())
}

type browserInfo struct {
	name     string
	size     int64
	modified time.Time
	dir      bool
}

func (info browserInfo) Name() string       { return info.name }
func (info browserInfo) Size() int64        { return info.size }
func (info browserInfo) ModTime() time.Time { return info.modified }
func (info browserInfo) IsDir() bool        { return info.dir }
func (info browserInfo) Sys() any           { return nil }
func (info browserInfo) Mode() fs.FileMode {
	if info.dir {
		return fs.ModeDir | 0555
	}
	return 0444
}
