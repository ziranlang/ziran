package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/tspath"
	"github.com/microsoft/TypeScript/tsc/internal/vfs"
	"github.com/microsoft/TypeScript/tsc/internal/vfs/osvfs"
)

type nativeOptions struct {
	modulePaths []string
	defines     []string
	target      string
	targetOS    string
	targetCPU   string
	entry       string
}

func (options nativeOptions) arguments(arguments []string, check bool) []string {
	if options.target != "" {
		if check {
			arguments = append(arguments, "--target="+options.target)
		} else {
			arguments = append(arguments, "--target", options.target)
		}
	}
	if options.targetOS != "" {
		arguments = append(arguments, "--target-os", options.targetOS)
	}
	if options.targetCPU != "" {
		arguments = append(arguments, "--target-cpu", options.targetCPU)
	}
	for _, path := range options.modulePaths {
		arguments = append(arguments, "--module-path", path)
	}
	for _, define := range options.defines {
		arguments = append(arguments, "--define", define)
	}
	return arguments
}

var browserMain func()

func main() {
	if runtime.GOOS == "js" {
		browserMain()
		return
	}
	cliMain()
}

func cliMain() {
	defer func() {
		if path, err := preludeDirectoryPath(); err == nil && path != "" {
			os.RemoveAll(path)
		}
	}()
	fix := flag.Bool("fix", false, "plan checked edits to authored native TypeScript")
	write := flag.Bool("write", false, "write edits planned by --fix")
	editRoot := flag.String("edit-root", "", "directory whose authored files may be edited by --fix")
	project := flag.String("project", "", "TypeScript project configuration")
	root := flag.String("root", "", "TypeScript source root for file arguments")
	out := flag.String("out", "", "new output directory")
	ziran := flag.String("ziran", "ziran", "Ziran compiler executable")
	checkTool := flag.String("check-tool", "", "zi2zir compiler executable")
	globals := flag.String("native-globals", "", "checked Ziran native declaration file")
	apiTool := flag.String("api-tool", "", "Ziran API tool for resolving native imports")
	nativeAPI := flag.String("native-api", "", "checked Ziran declaration manifest")
	nativeModules := make(map[string]string)
	flag.Func("native-module", "Ziran module and checked declaration as MODULE=FILE", func(value string) error {
		name, file, ok := strings.Cut(value, "=")
		if !ok || name == "" || file == "" {
			return fmt.Errorf("expected MODULE=FILE")
		}
		absolute, err := filepath.Abs(file)
		if err != nil {
			return err
		}
		path := filepath.ToSlash(absolute)
		if previous := nativeModules[path]; previous != "" && previous != name {
			return fmt.Errorf("declaration file has two native modules: %s and %s", previous, name)
		}
		nativeModules[path] = name
		return nil
	})
	var native nativeOptions
	flag.StringVar(&native.target, "native-target", "", "Ziran output target")
	flag.StringVar(&native.targetOS, "target-os", "", "Ziran target operating system")
	flag.StringVar(&native.targetCPU, "target-cpu", "", "Ziran target CPU")
	flag.StringVar(&native.entry, "entry", "", "selected Ziran module:function entry")
	flag.Func("define", "Ziran compile-time definition", func(value string) error {
		native.defines = append(native.defines, value)
		return nil
	})
	flag.Func("module-path", "Ziran module search path", func(value string) error {
		native.modulePaths = append(native.modulePaths, value)
		return nil
	})
	flag.Parse()
	if (!*fix && (*write || *editRoot != "" || *out == "")) || (*fix && *out != "") || (*project != "" && *root != "") || (*root != "" && flag.NArg() == 0) || (*root == "" && *project == "" && flag.NArg() != 0) {
		flag.Usage()
		os.Exit(2)
	}
	if *project == "" && *root == "" {
		*project = "tsconfig.json"
	}
	checker := []string{*ziran, "check"}
	if *checkTool != "" {
		checker = []string{*checkTool, "--check-only"}
	}
	if err := convert(context.Background(), *project, *root, flag.Args(), checker, *out, *globals, *nativeAPI, *apiTool, nativeModules, native, fixOptions{*fix, *write, *editRoot}); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

func convert(ctx context.Context, project, root string, sources, checker []string, output, globals, nativeAPI, apiTool string, nativeModules map[string]string, native nativeOptions, fixes fixOptions) error {
	fs := osvfs.FS()
	var imports nativeImportTable
	var preludeRoots []tspath.RootedFilePath
	var preludeRoot string
	if apiTool != "" && (nativeAPI != "" || len(nativeModules) != 0) {
		return frontendError{code: "ts2zi.native.api", message: "use API discovery or supply native declarations"}
	}
	if globals != "" {
		var err error
		globals, err = filepath.Abs(globals)
		if err != nil {
			return err
		}
		globals = filepath.ToSlash(globals)
	}
	if apiTool != "" || nativeAPI != "" || globals != "" {
		base, err := preludeBase(project, root)
		if err != nil {
			return err
		}
		preludeRoot = base
		fs, sources, preludeRoots, err = withPreludeRoots(base, fs, sources)
		if err != nil {
			return err
		}
	}
	if apiTool == "" && nativeAPI == "" && len(nativeModules) == 0 && len(preludeRoots) > 0 {
		// Plain conversions still type-check the prelude, whose Ziran imports
		// need projected declarations. Use the zi-api tool installed beside
		// ts2zi, the same pinned-tool convention the TypeScript drivers use.
		if adjacent := preludeAdjacentAPITool(); adjacent != "" {
			apiTool = adjacent
		}
	}
	if len(preludeRoots) > 0 && os.Getenv("ZIRAN_PACKAGE_MAP") == "" {
		if stdPath := preludeStandaloneStdPath(fs, native.modulePaths); stdPath != "" {
			native.modulePaths = append(native.modulePaths, stdPath)
		}
	}
	if apiTool != "" {
		if len(preludeRoots) > 0 {
			declarePreludeDirectory(filepath.Dir(preludeRoots[0].AsString()))
			declarePreludeStdPackage(fs, native.modulePaths)
		}
		directory, err := os.MkdirTemp("", "ts2zi-api-")
		if err != nil {
			return err
		}
		defer os.RemoveAll(directory)
		var projected string
		host := cliNativeDiscovery(ctx, apiTool, native)
		seeded := preludeSeeds(preludeRoots, fs, native.modulePaths)
		if len(preludeRoots) != 0 {
			for _, name := range preludeModuleNames() {
				key := discoveredImport{source: preludeRoots[0], name: name}
				if seeded[key] != "" || !strings.HasPrefix(name, "std/") {
					continue
				}
				path, err := host.resolve(key, preludeRoot)
				if err != nil {
					return err
				}
				if path == "" {
					message := "standard library module " + name + " not found; set ZIRAN_STD"
					if os.Getenv("ZIRAN_PACKAGE_MAP") != "" {
						message = "standard library module " + name + " not found in package map"
					}
					return frontendError{code: "ts2zi.std", message: message}
				}
			}
		}
		projected, imports, sources, err = discoverNativeAPI(ctx, fs, project, root, sources, directory, globals, nativeModules, host, seeded)
		if err != nil {
			return err
		}
		if projected != "" {
			globals = projected
		}
	}
	if nativeAPI != "" {
		if globals != "" || len(nativeModules) != 0 {
			return frontendError{code: "ts2zi.native.api", message: "use the declaration manifest or individual native declaration flags"}
		}
		var err error
		globals, imports, _, err = readNativeAPI(fs, nativeAPI, nativeModules)
		if err != nil {
			return err
		}
	}
	if fixes.enabled {
		return fixProject(ctx, fs, project, root, sources, globals, imports, nativeModules, fixes)
	}
	modules, err := convertModules(ctx, fs, project, root, sources, globals, imports, nativeModules, preludeRoots, native.entry)
	if err != nil {
		return err
	}
	parent := filepath.Dir(output)
	if err := os.MkdirAll(parent, 0755); err != nil {
		return err
	}
	stage, err := os.MkdirTemp(parent, ".ts2zi-")
	if err != nil {
		return err
	}
	defer os.RemoveAll(stage)
	stage, err = filepath.Abs(stage)
	if err != nil {
		return err
	}
	for _, module := range modules {
		path := filepath.Join(stage, module.Path)
		if err := os.MkdirAll(filepath.Dir(path), 0755); err != nil {
			return err
		}
		if err := os.WriteFile(path, []byte(module.text), 0644); err != nil {
			return err
		}
	}
	published := make([]moduleOutput, 0, len(modules))
	for _, module := range modules {
		if module.injected {
			continue
		}
		published = append(published, module)
	}
	receipt := struct {
		Version   int            `json:"schema_version"`
		Converter string         `json:"converter"`
		Sources   []string       `json:"sources"`
		Modules   []moduleOutput `json:"modules"`
	}{Version: 1, Converter: "ts2zi", Modules: published}
	for _, module := range published {
		receipt.Sources = append(receipt.Sources, module.Path)
	}
	data, err := json.MarshalIndent(receipt, "", "  ")
	if err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(stage, "receipt.json"), append(data, '\n'), 0644); err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(stage, "sources.map"), []byte(encodeSourceMap(modules)), 0600); err != nil {
		return err
	}
	return checkModules(ctx, checker, stage, output, modules, native)
}

func convertModules(ctx context.Context, fs vfs.FS, project, root string, sources []string, globals string, imports nativeImportTable, nativeModules map[string]string, preludeRoots []tspath.RootedFilePath, entries ...string) ([]moduleOutput, error) {
	if preludeRoots == nil && globals != "" {
		base, err := preludeBase(project, root)
		if err != nil {
			return nil, err
		}
		fs, sources, preludeRoots, err = withPreludeRoots(base, fs, sources)
		if err != nil {
			return nil, err
		}
	}
	if preludeRoots != nil {
		if imports == nil {
			imports = make(nativeImportTable)
		}
		for source, prelude := range preludeImports(preludeRoots, nativeModules) {
			if imports[source] == nil {
				imports[source] = prelude
			}
		}
	}
	program, rewrites, err := openProject(ctx, fs, project, root, sources, globals, imports, preludeRoots)
	if err != nil {
		return nil, err
	}
	if err := preludeValidate(ctx, program, preludeRoots); err != nil {
		return nil, err
	}
	if globals != "" {
		declaration := program.GetSourceFile(tspath.ToRootedFilePath(globals, ""))
		if declaration == nil || !declaration.IsDeclarationFile {
			return nil, frontendError{code: "ts2zi.native.globals", message: "include the native declaration file in the tsconfig project: " + globals}
		}
	}
	modules, err := lowerProject(ctx, program, globals, nativeModules, rewrites, entries, preludeRoots)
	if err != nil {
		return nil, err
	}
	if len(modules) == 0 {
		return nil, frontendError{code: "ts2zi.project.empty", message: "project has no TypeScript implementation files"}
	}
	return modules, nil
}

func encodeSourceMap(modules []moduleOutput) string {
	var sourceMap strings.Builder
	sourceMap.WriteString("ziran-sources-v3\n")
	for _, module := range modules {
		if module.injected {
			continue
		}
		fmt.Fprintln(&sourceMap, hex.EncodeToString([]byte(module.Source)))
		fmt.Fprintln(&sourceMap, hex.EncodeToString([]byte(module.Path)))
		sources := map[string]int{module.Source: 0}
		sourceMap.WriteByte('1')
		for _, line := range module.Lines {
			if _, seen := sources[line.Path]; line.Line > 0 && !seen {
				sources[line.Path] = len(sources)
				sourceMap.WriteByte(' ')
				sourceMap.WriteString(hex.EncodeToString([]byte(line.Path)))
			}
		}
		sourceMap.WriteByte('\n')
		specifiers := make(map[int]importPosition, len(module.imports))
		for index, position := range module.imports {
			if index > 0 {
				sourceMap.WriteByte(' ')
			}
			fmt.Fprintf(&sourceMap, "%d %d %d", position.generatedLine, position.authoredLine, position.authoredCol)
			specifiers[position.generatedLine] = position
		}
		sourceMap.WriteByte('\n')
		for index, line := range module.Lines {
			if index > 0 {
				sourceMap.WriteByte(' ')
			}
			if specifier, ok := specifiers[index+1]; ok {
				fmt.Fprintf(&sourceMap, "0:%d:%d", specifier.authoredLine, specifier.authoredCol)
			} else if line.Line > 0 {
				fmt.Fprintf(&sourceMap, "%d:%d:%d", sources[line.Path], line.Line, line.Column)
			} else {
				sourceMap.WriteByte('-')
			}
		}
		sourceMap.WriteByte('\n')
	}
	return sourceMap.String()
}

// declarePreludeStage publishes the injected prelude modules in the package
// map. The stage folder becomes the conversion output folder when the checker
// publishes, so consumers need rows for that folder and its module paths; the
// checker itself runs before the rename, so it receives a copy of the map whose
// rows point at the staged files. Returns the checker map copy path, or an
// empty string when no package map is active.
func declarePreludeStage(stage string, publish string, modules []moduleOutput) string {
	mapPath := os.Getenv("ZIRAN_PACKAGE_MAP")
	if mapPath == "" {
		return ""
	}
	parent, err := filepath.Abs(filepath.Dir(stage))
	if err != nil {
		return ""
	}
	if resolved, err := filepath.EvalSymlinks(parent); err == nil {
		parent = resolved
	}
	stage, err = filepath.Abs(stage)
	if err != nil {
		return ""
	}
	if resolved, err := filepath.EvalSymlinks(stage); err == nil {
		stage = resolved
	}
	publish, err = filepath.Abs(publish)
	if err != nil {
		return ""
	}
	publish = filepath.Join(parent, filepath.Base(publish))
	parent = filepath.ToSlash(parent)
	stage = filepath.ToSlash(stage)
	publish = filepath.ToSlash(publish)
	consumerRows := "P\troot\t" + parent + "\n"
	stageRows := "P\troot\t" + stage + "\n"
	for _, module := range modules {
		if !module.injected {
			continue
		}
		name := strings.TrimSuffix(module.Path, ".zi")
		consumerRows += "M\troot\t" + name + "\t" + publish + "/" + module.Path + "\n"
		stageRows += "M\troot\t" + name + "\t" + stage + "/" + module.Path + "\n"
	}
	data, err := os.ReadFile(mapPath)
	if err != nil {
		return ""
	}
	original := string(data)
	stageAdditions := missingRows(original, stageRows)
	consumerAdditions := missingRows(original, consumerRows)
	if consumerAdditions != "" {
		file, err := os.OpenFile(mapPath, os.O_APPEND|os.O_WRONLY, 0644)
		if err == nil {
			if len(original) > 0 && original[len(original)-1] != 10 {
				file.WriteString("\n")
			}
			file.WriteString(consumerAdditions)
			file.Close()
		}
	}
	original += stageAdditions
	copy, err := os.CreateTemp("", "ts2zi-map-")
	if err != nil {
		return ""
	}
	path := copy.Name()
	_, writeErr := copy.WriteString(original)
	closeErr := copy.Close()
	if writeErr != nil || closeErr != nil {
		os.Remove(path)
		return ""
	}
	return path
}

// missingRows returns the newline-terminated rows of block that are not
// already present in text.
func missingRows(text string, block string) string {
	var missing string
	at := 0
	for at < len(block) {
		stop := at + strings.Index(block[at:], "\n") + 1
		line := block[at:stop]
		if !strings.Contains(text, line) {
			missing += line
		}
		at = stop
	}
	return missing
}

// declarePreludeDirectory adds the materialized prelude source folder to the
// package map as a root-owned generated folder. Discovery and storage
// projection subprocesses read the same map and require every declaration
// requester to live inside the package graph.
func declarePreludeDirectory(directory string) {
	mapPath := os.Getenv("ZIRAN_PACKAGE_MAP")
	if mapPath == "" {
		return
	}
	resolved, err := filepath.Abs(directory)
	if err != nil {
		return
	}
	if link, err := filepath.EvalSymlinks(resolved); err == nil {
		resolved = link
	}
	row := "P\troot\t" + filepath.ToSlash(resolved) + "\n"
	data, err := os.ReadFile(mapPath)
	if err != nil || strings.Contains(string(data), row) {
		return
	}
	file, err := os.OpenFile(mapPath, os.O_APPEND|os.O_WRONLY, 0644)
	if err != nil {
		return
	}
	defer file.Close()
	if len(data) > 0 && data[len(data)-1] != 10 {
		file.WriteString("\n")
	}
	file.WriteString(row)
}

func checkModules(ctx context.Context, checker []string, root, publish string, modules []moduleOutput, native nativeOptions) error {
	arguments := native.arguments(append(checker[1:], "--checks", "--diagnostics=json", "--publish-to", publish, "--root", root), true)
	for _, module := range modules {
		arguments = append(arguments, filepath.Join(root, module.Path))
	}
	mapCopy := declarePreludeStage(root, publish, modules)
	if mapCopy != "" {
		defer os.Remove(mapCopy)
	}
	command := exec.CommandContext(ctx, checker[0], arguments...)
	command.Env = append(os.Environ(), "ZIRAN_CONVERTED_SOURCES="+filepath.Join(root, "sources.map"))
	if mapCopy != "" {
		command.Env = append(command.Env, "ZIRAN_PACKAGE_MAP="+mapCopy)
	}
	output, err := command.CombinedOutput()
	if err == nil {
		return nil
	}
	if len(output) == 0 {
		return fmt.Errorf("convert.check: %w", err)
	}
	var text strings.Builder
	scanner := bufio.NewScanner(bytes.NewReader(output))
	for scanner.Scan() {
		line := scanner.Text()
		var diagnostic struct {
			Path    string `json:"path"`
			Code    string `json:"code"`
			Message string `json:"message"`
			Line    int    `json:"line"`
			Column  int    `json:"column"`
		}
		if json.Unmarshal([]byte(line), &diagnostic) == nil && diagnostic.Code != "" {
			line = frontendError{sourceSpan{Path: diagnostic.Path, Line: diagnostic.Line, Column: diagnostic.Column}, diagnostic.Code, diagnostic.Message}.Error()
		}
		if text.Len() != 0 {
			text.WriteByte('\n')
		}
		text.WriteString(line)
	}
	return fmt.Errorf("%s", text.String())
}
