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
	if apiTool != "" && (nativeAPI != "" || len(nativeModules) != 0) {
		return frontendError{code: "ts2zi.native.api", message: "use API discovery or supply native declarations"}
	}
	if apiTool != "" {
		directory, err := os.MkdirTemp("", "ts2zi-api-")
		if err != nil {
			return err
		}
		defer os.RemoveAll(directory)
		var projected string
		projected, imports, sources, err = discoverNativeAPI(ctx, fs, project, root, sources, directory, nativeModules, cliNativeDiscovery(ctx, apiTool, native))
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
	if globals != "" {
		var err error
		globals, err = filepath.Abs(globals)
		if err != nil {
			return err
		}
		globals = filepath.ToSlash(globals)
	}
	if fixes.enabled {
		return fixProject(ctx, fs, project, root, sources, globals, imports, nativeModules, fixes)
	}
	modules, err := convertModules(ctx, fs, project, root, sources, globals, imports, nativeModules, native.entry)
	if err != nil {
		return err
	}
	if _, err := os.Lstat(output); err == nil || !os.IsNotExist(err) {
		if err != nil {
			return err
		}
		return frontendError{code: "ts2zi.output.exists", message: "output already exists: " + output}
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
	inventory := struct {
		Version int            `json:"schema_version"`
		Modules []moduleOutput `json:"modules"`
	}{Version: 1, Modules: modules}
	data, err := json.MarshalIndent(inventory, "", "  ")
	if err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(stage, "manifest.json"), append(data, '\n'), 0644); err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(stage, "sources.map"), []byte(encodeSourceMap(modules)), 0600); err != nil {
		return err
	}
	if err := checkModules(ctx, checker, stage, modules, native); err != nil {
		return err
	}
	return os.Rename(stage, output)
}

func convertModules(ctx context.Context, fs vfs.FS, project, root string, sources []string, globals string, imports nativeImportTable, nativeModules map[string]string, entries ...string) ([]moduleOutput, error) {
	program, rewrites, err := openProject(ctx, fs, project, root, sources, globals, imports)
	if err != nil {
		return nil, err
	}
	if globals != "" {
		declaration := program.GetSourceFile(tspath.ToRootedFilePath(globals, ""))
		if declaration == nil || !declaration.IsDeclarationFile {
			return nil, frontendError{code: "ts2zi.native.globals", message: "include the native declaration file in the tsconfig project: " + globals}
		}
	}
	modules, err := lowerProject(ctx, program, globals, nativeModules, rewrites, entries)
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
	sourceMap.WriteString("ts2zi-sources-v2\n")
	for _, module := range modules {
		fmt.Fprintln(&sourceMap, hex.EncodeToString([]byte(module.Source)))
		fmt.Fprintln(&sourceMap, hex.EncodeToString([]byte(module.Path)))
		for index, position := range module.imports {
			if index > 0 {
				sourceMap.WriteByte(' ')
			}
			fmt.Fprintf(&sourceMap, "%d %d %d", position.generatedLine, position.authoredLine, position.authoredCol)
		}
		sourceMap.WriteByte('\n')
	}
	return sourceMap.String()
}

func checkModules(ctx context.Context, checker []string, root string, modules []moduleOutput, native nativeOptions) error {
	arguments := native.arguments(append(checker[1:], "--checks", "--diagnostics=json", "--root", root), true)
	for _, module := range modules {
		arguments = append(arguments, filepath.Join(root, module.Path))
	}
	command := exec.CommandContext(ctx, checker[0], arguments...)
	command.Env = append(os.Environ(), "ZIRAN_CONVERTED_SOURCES="+filepath.Join(root, "sources.map"))
	output, err := command.CombinedOutput()
	if err == nil {
		return nil
	}
	if len(output) == 0 {
		return fmt.Errorf("ts2zi.ziran.check: %w", err)
	}
	var text strings.Builder
	scanner := bufio.NewScanner(bytes.NewReader(output))
	for scanner.Scan() {
		line := scanner.Text()
		if item, ok := checkedDiagnostic(line, root, modules); ok {
			line = item.Error()
		} else {
			line = checkedLawEvidence(line, root, modules)
		}
		if text.Len() != 0 {
			text.WriteByte('\n')
		}
		text.WriteString(line)
	}
	if scanner.Err() != nil {
		return scanner.Err()
	}
	return fmt.Errorf("%s", text.String())
}

func checkedDiagnostic(line, root string, modules []moduleOutput) (frontendError, bool) {
	var diagnostic struct {
		Path    string `json:"path"`
		Code    string `json:"code"`
		Message string `json:"message"`
		Line    int    `json:"line"`
	}
	if json.Unmarshal([]byte(line), &diagnostic) != nil || diagnostic.Code == "" {
		return frontendError{}, false
	}
	span, ok := checkedSourceSpan(diagnostic.Path, diagnostic.Line, root, modules)
	return frontendError{span, diagnostic.Code, diagnostic.Message}, ok
}

func checkedLawEvidence(line, root string, modules []moduleOutput) string {
	var evidence map[string]json.RawMessage
	var location struct {
		File   string `json:"file"`
		Line   int    `json:"line"`
		Column int    `json:"column"`
	}
	if json.Unmarshal([]byte(line), &evidence) != nil || evidence["law"] == nil || json.Unmarshal(evidence["span"], &location) != nil {
		return line
	}
	span, ok := checkedSourceSpan(location.File, location.Line, root, modules)
	if !ok {
		return line
	}
	location.File, location.Line, location.Column = span.Path, span.Line, span.Column
	locationJSON, err := json.Marshal(location)
	if err != nil {
		return line
	}
	evidence["span"] = locationJSON
	mapped, err := json.Marshal(evidence)
	if err != nil {
		return line
	}
	return string(mapped)
}

func checkedSourceSpan(path string, line int, root string, modules []moduleOutput) (sourceSpan, bool) {
	if filepath.IsAbs(path) {
		relative, err := filepath.Rel(root, path)
		if err != nil {
			return sourceSpan{}, false
		}
		path = relative
	}
	for _, module := range modules {
		if path == module.Path && line > 0 && line <= len(module.Lines) {
			return module.Lines[line-1], true
		}
	}
	return sourceSpan{}, false
}
