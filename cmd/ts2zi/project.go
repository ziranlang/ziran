package main

import (
	"context"
	"fmt"
	"path/filepath"
	"slices"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/astnav"
	"github.com/microsoft/TypeScript/tsc/internal/bundled"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/core"
	"github.com/microsoft/TypeScript/tsc/internal/module"
	"github.com/microsoft/TypeScript/tsc/internal/tsoptions"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
	"github.com/microsoft/TypeScript/tsc/internal/vfs"
)

type sourceSpan struct {
	Path   string `json:"path"`
	Start  int    `json:"start"`
	End    int    `json:"end"`
	Line   int    `json:"line"`
	Column int    `json:"column"`
}

func spanAt(file *ast.SourceFile, start, end int) sourceSpan {
	start = min(max(0, start), len(file.Text()))
	end = min(max(start, end), len(file.Text()))
	lines := file.ECMALineMap()
	line, exact := slices.BinarySearch(lines, core.TextPos(start))
	if !exact {
		line--
	}
	return sourceSpan{
		Path: file.FileName().AsString(), Start: start, End: end,
		Line: line + 1, Column: start - int(lines[line]) + 1,
	}
}

func sourceLocationPath(program *compiler.Program, source string) string {
	root := program.GetCurrentDirectory().AsString()
	relative, err := filepath.Rel(root, source)
	underRoot := err == nil && filepath.IsLocal(relative)
	for directory := filepath.Dir(source); ; directory = filepath.Dir(directory) {
		manifest := tspath.ToRootedFilePath(filepath.ToSlash(filepath.Join(directory, "ziran.toml")), "")
		if text, ok := program.Host().FS().ReadFile(manifest); ok {
			if name := manifestPackageName(text); name != "" {
				rootInPackage, err := filepath.Rel(directory, root)
				if !underRoot || (err == nil && filepath.IsLocal(rootInPackage) && rootInPackage != ".") {
					path, _ := filepath.Rel(directory, source)
					return name + "/" + filepath.ToSlash(path)
				}
				break
			}
		}
		if filepath.Dir(directory) == directory {
			break
		}
	}
	if underRoot {
		return filepath.ToSlash(relative)
	}
	return source
}

func manifestPackageName(text string) string {
	inPackage := false
	for _, line := range strings.Split(text, "\n") {
		line = strings.TrimSpace(line)
		if strings.HasPrefix(line, "[") {
			inPackage = strings.HasPrefix(line, "[package]")
			continue
		}
		if !inPackage {
			continue
		}
		key, value, assigned := strings.Cut(line, "=")
		if !assigned || strings.TrimSpace(key) != "name" {
			continue
		}
		value, quoted := strings.CutPrefix(strings.TrimSpace(value), `"`)
		if !quoted {
			return ""
		}
		name, _, quoted := strings.Cut(value, `"`)
		if quoted {
			return name
		}
		return ""
	}
	return ""
}

func nodeSpan(file *ast.SourceFile, node *ast.Node) sourceSpan {
	return spanAt(file, astnav.GetStartOfNode(node, file, false), node.End())
}

type frontendError struct {
	span    sourceSpan
	code    string
	message string
}

func (err frontendError) Error() string {
	if err.span.Path == "" {
		return fmt.Sprintf("%s: %s", err.code, err.message)
	}
	return fmt.Sprintf("%s:%d:%d: %s: %s", err.span.Path, err.span.Line, err.span.Column, err.code, err.message)
}

func tsgoErrors(diagnostics []*ast.Diagnostic, rewrites sourceRewrites) error {
	if len(diagnostics) == 0 {
		return nil
	}
	ordered := slices.Clone(diagnostics)
	slices.SortStableFunc(ordered, ast.CompareDiagnostics)
	var result strings.Builder
	for _, diagnostic := range ordered {
		issue := frontendError{code: fmt.Sprintf("TS%d", diagnostic.Code()), message: diagnostic.String()}
		if file := diagnostic.File(); file != nil {
			issue.span = rewrites.span(file, diagnostic.Pos(), diagnostic.End())
		}
		if result.Len() > 0 {
			result.WriteByte('\n')
		}
		result.WriteString(issue.Error())
	}
	return fmt.Errorf("%s", result.String())
}

func projectConfig(fs vfs.FS, configPath, root string, sources []string, nativeContext bool) (*tsoptions.ParsedCommandLine, error) {
	if configPath == "" {
		absolute, err := filepath.Abs(root)
		if err != nil {
			return nil, err
		}
		base := tspath.ToRootedDirectoryPath(filepath.ToSlash(absolute), "")
		files, err := sourceFiles(sources)
		if err != nil {
			return nil, err
		}
		options := &core.CompilerOptions{
			Strict: core.TSTrue, Target: core.ScriptTargetES2022, Module: core.ModuleKindESNext,
			ModuleResolution: core.ModuleResolutionKindBundler, Jsx: core.JsxEmitPreserve,
			NoEmit: core.TSTrue, AllowImportingTsExtensions: core.TSTrue, AllowArbitraryExtensions: core.TSTrue,
		}
		return tsoptions.NewParsedCommandLine(options, files, nil, base, fs.CaseSensitivity()), nil
	}
	absolute, err := filepath.Abs(configPath)
	if err != nil {
		return nil, err
	}
	configFile := tspath.ToRootedFilePath(filepath.ToSlash(absolute), "")
	config, diagnostics := tsoptions.GetParsedCommandLineOfConfigFile(configFile, &core.CompilerOptions{}, nil, tsoptions.NewDefaultParseConfigHost(fs), nil)
	if err := tsgoErrors(diagnostics, nil); err != nil {
		return nil, err
	}
	if config == nil {
		return nil, frontendError{code: "ts2zi.project.config", message: "cannot load " + configPath}
	}
	injected := preludeInjectedSources(sources)
	if len(injected) > 0 {
		authored := make([]string, 0, len(sources))
		for _, source := range sources {
			if !injected[source] {
				authored = append(authored, source)
			}
		}
		if len(authored) > 0 {
			files, err := sourceFiles(authored)
			if err != nil {
				return nil, err
			}
			config = config.WithFileNames(files)
		}
	} else if len(sources) > 0 {
		files, err := sourceFiles(sources)
		if err != nil {
			return nil, err
		}
		config = config.WithFileNames(files)
	}
	if nativeContext {
		// Explicit Ziran context roots own this checked graph. Editor solution
		// references point at its generated output and cannot be compiler inputs.
		// Keep authored options, source/config diagnostics and import checking.
		config = config.WithFileNames(config.FileNames())
		config.ParsedConfig.ProjectReferences = nil
	}
	return config, nil
}

func sourceFiles(sources []string) ([]tspath.RootedFilePath, error) {
	files := make([]tspath.RootedFilePath, 0, len(sources))
	seen := make(map[tspath.RootedFilePath]bool, len(sources))
	for _, source := range sources {
		path, err := filepath.Abs(source)
		if err != nil {
			return nil, err
		}
		file := tspath.ToRootedFilePath(filepath.ToSlash(path), "")
		if !seen[file] {
			files = append(files, file)
			seen[file] = true
		}
	}
	return files, nil
}

func openProject(ctx context.Context, baseFS vfs.FS, configPath, root string, sources []string, globals string, imports nativeImportTable, preludeRoots []tspath.RootedFilePath, nativeContext bool) (*compiler.Program, sourceRewrites, error) {
	program, rewrites, err := prepareProject(ctx, baseFS, configPath, root, sources, globals, imports, preludeRoots, nativeContext)
	if err != nil {
		return nil, nil, err
	}
	if err := tsgoErrors(projectDiagnostics(ctx, program), rewrites); err != nil {
		return nil, nil, err
	}
	return program, rewrites, nil
}

func projectDiagnostics(ctx context.Context, program *compiler.Program) []*ast.Diagnostic {
	return compiler.GetDiagnosticsOfAnyProgram(ctx, program, nil, false, program.GetBindDiagnostics, program.GetSemanticDiagnostics)
}

func prepareProject(ctx context.Context, baseFS vfs.FS, configPath, root string, sources []string, globals string, imports nativeImportTable, preludeRoots []tspath.RootedFilePath, nativeContext bool) (*compiler.Program, sourceRewrites, error) {
	fs := bundled.WrapFS(baseFS)
	host := compiler.NewCompilerHost(fs, bundled.LibPath(), nil, nil, nil)
	config, err := projectConfig(fs, configPath, root, sources, nativeContext)
	if err != nil {
		return nil, nil, err
	}
	if config.CompilerOptions().NoCheck == core.TSTrue {
		return nil, nil, frontendError{code: "ts2zi.project.no_check", message: "compilerOptions.noCheck disables the type checker required by ts2zi"}
	}
	if globals != "" {
		path := tspath.ToRootedFilePath(globals, "")
		if files := config.FileNames(); !slices.Contains(files, path) {
			config = config.WithFileNames(append(slices.Clone(files), path))
		}
	}
	if len(preludeRoots) > 0 {
		additions := make([]tspath.RootedFilePath, 0, len(preludeRoots))
		files := config.FileNames()
		for _, root := range preludeRoots {
			path := tspath.ToRootedFilePath(filepath.ToSlash(root.AsString()), "")
			if !slices.Contains(files, path) {
				additions = append(additions, path)
			}
		}
		if len(additions) > 0 {
			config = config.WithFileNames(append(slices.Clone(files), additions...))
		}
	}
	options := compiler.ProgramOptions{
		ProgramConfig: compiler.ProgramConfig{Config: config},
		ProgramHosts:  compiler.ProgramHosts{Host: host},
	}
	if len(imports) > 0 {
		options.CreateModuleResolver = func(options module.ResolverOptions) module.Resolver {
			return nativeModuleResolver{Resolver: module.NewResolver(options), imports: imports, caseSensitivity: fs.CaseSensitivity()}
		}
	}
	program, err := compiler.NewProgram(ctx, options)
	if err != nil {
		return nil, nil, err
	}
	if declarations := projectCallableExports(ctx, program, imports); len(declarations) > 0 {
		options.Host = sourceRewriteHost{CompilerHost: options.Host, rewrites: declarations}
		program, err = compiler.NewProgram(ctx, options)
		if err != nil {
			return nil, nil, err
		}
	}
	var rewrites sourceRewrites
	if globals != "" {
		if err := tsgoErrors(program.GetSyntacticDiagnostics(ctx, nil), nil); err != nil {
			return nil, nil, err
		}
		rewrites, err = rewriteNativeJSX(ctx, program)
		if err != nil {
			return nil, nil, err
		}
		if len(rewrites) > 0 {
			options.Host = sourceRewriteHost{CompilerHost: options.Host, rewrites: rewrites}
			program, err = compiler.NewProgram(ctx, options)
			if err != nil {
				return nil, nil, err
			}
		}
	}
	return program, rewrites, nil
}
