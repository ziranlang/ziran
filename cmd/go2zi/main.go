// go2zi translates a checked Go package to Ziran source.
package main

import (
	"bytes"
	"context"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"go/ast"
	"go/build"
	"go/importer"
	"go/parser"
	"go/scanner"
	"go/token"
	"go/types"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"slices"
	"strconv"
	"strings"
	"syscall"
	"time"
)

const toolName = "go2zi"

type diagnostic struct {
	Code    string `json:"code"`
	File    string `json:"file,omitempty"`
	Line    int    `json:"line,omitempty"`
	Column  int    `json:"column,omitempty"`
	Message string `json:"message"`
}

func (d diagnostic) Error() string {
	if d.File != "" {
		return fmt.Sprintf("%s:%d:%d: %s: %s", d.File, d.Line, d.Column, d.Code, d.Message)
	}
	return d.Code + ": " + d.Message
}

func located(code string, pos token.Position, message string) diagnostic {
	return diagnostic{code, pos.Filename, pos.Line, pos.Column, message}
}

type report struct {
	SchemaVersion int      `json:"schema_version"`
	Converter     string   `json:"converter"`
	Package       string   `json:"package"`
	Entry         string   `json:"entry,omitempty"`
	Sources       []string `json:"sources"`
}

type options struct {
	output, checker, std, entry string
	goos, goarch, diagnostics   string
	tags                        buildTagsFlag
}

func main() {
	flags := flag.NewFlagSet(toolName, flag.ContinueOnError)
	flags.SetOutput(os.Stderr)
	var opts options
	flags.StringVar(&opts.output, "o", "", "new directory for the converted .zi files")
	flags.StringVar(&opts.checker, "ziran", "", "path to ziran (defaults to the sibling tool, then PATH)")
	flags.StringVar(&opts.std, "std", "", "Ziran standard module path (defaults to the toolchain's standard modules)")
	flags.StringVar(&opts.entry, "entry", "", "Go function name to use as the Ziran executable entry")
	flags.StringVar(&opts.goos, "goos", build.Default.GOOS, "Go build profile operating system")
	flags.StringVar(&opts.goarch, "goarch", build.Default.GOARCH, "Go build profile architecture")
	flags.Var(&opts.tags, "tags", "Go build tags (same syntax as go build -tags)")
	flags.StringVar(&opts.diagnostics, "diagnostics", "text", "diagnostic format (text or json)")
	flags.Usage = func() {
		fmt.Fprintln(flags.Output(), "usage: go2zi -o DIR [options] GO-DIR | FILE.go ...")
		flags.PrintDefaults()
	}
	if err := flags.Parse(os.Args[1:]); err != nil {
		if errors.Is(err, flag.ErrHelp) {
			return
		}
		os.Exit(2)
	}
	if opts.output == "" || flags.NArg() == 0 || (opts.diagnostics != "text" && opts.diagnostics != "json") {
		flags.Usage()
		os.Exit(2)
	}
	if err := run(opts, flags.Args()); err != nil {
		var d diagnostic
		if !errors.As(err, &d) {
			d = located("go2zi.input", token.Position{}, err.Error())
		}
		if opts.diagnostics == "json" {
			_ = json.NewEncoder(os.Stderr).Encode(d)
		} else {
			fmt.Fprintln(os.Stderr, d.Error())
		}
		os.Exit(1)
	}
}

func inputPaths(args []string, profile build.Context) ([]string, error) {
	first, err := os.Stat(args[0])
	if err != nil {
		return nil, err
	}
	if !first.IsDir() {
		paths := slices.Clone(args)
		for i, path := range paths {
			paths[i], err = filepath.Abs(path)
			if err != nil {
				return nil, err
			}
		}
		slices.Sort(paths)
		for i, path := range paths {
			if filepath.Ext(path) != ".go" {
				return nil, fmt.Errorf("expected a .go file: %s", path)
			}
			if filepath.Dir(path) != filepath.Dir(paths[0]) || i > 0 && path == paths[i-1] {
				return nil, fmt.Errorf("Go file inputs must be distinct files in one directory: %s", path)
			}
		}
		return paths, nil
	}
	if len(args) != 1 {
		return nil, fmt.Errorf("a Go directory must be the sole input")
	}
	entries, err := os.ReadDir(args[0])
	if err != nil {
		return nil, err
	}
	selected, selectionErr := profile.ImportDir(args[0], 0)
	if selected == nil {
		return nil, selectionErr
	}
	nativeInputs := make(map[string]bool)
	for _, name := range selected.SFiles {
		nativeInputs[name] = true
	}
	for _, name := range selected.SysoFiles {
		nativeInputs[name] = true
	}
	var paths []string
	for _, entry := range entries {
		name := entry.Name()
		if entry.IsDir() || strings.HasSuffix(name, "_test.go") {
			continue
		}
		ext := filepath.Ext(name)
		if ext != ".go" && ext != ".s" && ext != ".S" && ext != ".sx" && ext != ".syso" {
			continue
		}
		match, err := profile.MatchFile(args[0], name)
		if err != nil {
			return nil, err
		}
		if !match {
			continue
		}
		if ext != ".go" {
			if !nativeInputs[name] {
				continue
			}
			return nil, located("go2zi.unsupported", token.Position{Filename: filepath.Join(args[0], name)}, "native assembly or object code requires recoverable exporter ABI metadata")
		}
		paths = append(paths, filepath.Join(args[0], name))
	}
	if len(paths) == 0 {
		return nil, fmt.Errorf("no Go source files for %s/%s in %s", profile.GOOS, profile.GOARCH, args[0])
	}
	return paths, nil
}

func sourceCheck(opts options, root, output string, sources []string, native, mapped bool) error {
	checker := opts.checker
	if checker == "" {
		if path, err := os.Executable(); err == nil {
			candidate := filepath.Join(filepath.Dir(path), "ziran")
			if _, err := os.Stat(candidate); err == nil {
				checker = candidate
			}
		}
		if checker == "" {
			checker = "ziran"
		}
	}
	args := []string{"check", "--root", root}
	if opts.std != "" {
		args = append(args, "--module-path", opts.std)
	}
	for _, source := range sources {
		args = append(args, filepath.Join(root, source))
	}
	ctx, cancel := context.WithTimeout(context.Background(), 2*time.Minute)
	defer cancel()
	check := func(args []string) error {
		command := exec.CommandContext(ctx, checker, args...)
		if mapped {
			command.Env = append(os.Environ(), "ZIRAN_CONVERTED_SOURCES="+filepath.Join(root, "sources.map"))
		}
		out, err := command.CombinedOutput()
		if err == nil {
			return nil
		}
		if ctx.Err() != nil {
			err = ctx.Err()
		}
		message := strings.TrimSpace(string(out))
		if message == "" {
			message = err.Error()
		}
		return located("convert.check", token.Position{}, message)
	}
	publish := append([]string{args[0], "--publish-to", output}, args[1:]...)
	if !native {
		return check(publish)
	}
	if err := check(args); err != nil {
		return err
	}
	return check(append([]string{publish[0], "--target=go"}, publish[1:]...))
}

func run(opts options, args []string) error {
	output, err := filepath.Abs(opts.output)
	if err != nil {
		return err
	}
	profile := build.Default
	profile.GOOS, profile.GOARCH = opts.goos, opts.goarch
	profile.BuildTags, err = parseBuildTags(string(opts.tags))
	if err != nil {
		return err
	}
	for _, tag := range profile.BuildTags {
		if strings.Contains(tag, ",") {
			return fmt.Errorf("-tags space-separated list contains comma")
		}
	}
	paths, err := inputPaths(args, profile)
	if err != nil {
		return err
	}
	conversion, err := load(paths, profile, string(opts.tags))
	if err != nil {
		return err
	}
	files, result, err := conversion.translate(opts.entry)
	if err != nil {
		return err
	}

	// Stage output in the destination's parent so publication is one rename.
	stage, err := os.MkdirTemp(filepath.Dir(output), ".go2zi-")
	if err != nil {
		return err
	}
	defer os.RemoveAll(stage)
	for _, name := range result.Sources {
		path := filepath.Join(stage, name)
		if err := os.MkdirAll(filepath.Dir(path), 0755); err != nil {
			return err
		}
		if err := os.WriteFile(path, files[name], 0644); err != nil {
			return err
		}
	}
	result.SchemaVersion, result.Converter = 1, "go2zi"
	metadata, err := json.MarshalIndent(result, "", "  ")
	if err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(stage, "receipt.json"), append(metadata, '\n'), 0644); err != nil {
		return err
	}
	mapped := false
	for _, name := range result.Sources {
		_, found := conversion.lineMaps[name]
		mapped = mapped || found
	}
	if mapped {
		data, err := sourceMap(conversion.lineMaps, result.Sources)
		if err != nil {
			return err
		}
		if err := os.WriteFile(filepath.Join(stage, "sources.map"), data, 0644); err != nil {
			return err
		}
	}
	return sourceCheck(opts, stage, output, result.Sources, conversion.native, mapped)
}

func parseDiagnostic(err error) error {
	var list scanner.ErrorList
	if errors.As(err, &list) && len(list) > 0 {
		return located("go2zi.syntax", list[0].Pos, list[0].Msg)
	}
	return err
}

func load(paths []string, profile build.Context, tags string) (*converter, error) {
	c := &converter{
		nativeProfile: profile,
		buildProfile:  profile,
		buildTags:     tags,
		fset:          token.NewFileSet(), lineMaps: make(map[string]moduleLines), modules: make(map[*ast.File]*module), bindings: make(map[types.Object]binding),
		usedNames: make(map[string]int), uses: make(map[types.Object]int), tables: make(map[types.Object]*ast.CompositeLit),
		skipped: make(map[ast.Node]bool), enums: make(map[types.Object][]enumMember),
		helpers: make(map[types.Object]bool), fields: make(map[*types.Var]string), adapters: make(map[types.Object]adapters),
		mapOptions: make(map[types.Object]types.Type),
		folded:     make(map[*ast.BasicLit]types.Object),
	}
	var astFiles []*ast.File
	for _, path := range paths {
		file, err := parser.ParseFile(c.fset, path, nil, parser.ParseComments|parser.SkipObjectResolution)
		if err != nil {
			return nil, parseDiagnostic(err)
		}
		astFiles = append(astFiles, file)
	}
	if err := c.prepareCallbacks(astFiles); err != nil {
		return nil, err
	}
	if err := c.prepareCForeigns(astFiles); err != nil {
		return nil, err
	}
	for _, file := range astFiles {
		for _, spec := range file.Imports {
			known := c.cCallbacks != nil && c.cCallbacks.files[file]
			if spec.Path.Value == `"C"` || spec.Path.Value == `"unsafe"` && sourceOf(file) == "" && !known {
				return nil, c.unsupported(spec, "cgo and unsafe imports require recoverable exporter ABI metadata")
			}
		}
	}
	c.info = &types.Info{Types: make(map[ast.Expr]types.TypeAndValue), Defs: make(map[*ast.Ident]types.Object), Uses: make(map[*ast.Ident]types.Object), Implicits: make(map[ast.Node]types.Object), Selections: make(map[*ast.SelectorExpr]*types.Selection)}
	resolver, err := packageImporter(c.fset, paths[0], astFiles, profile, tags, c.info)
	if err != nil {
		return nil, err
	}
	configuration := &types.Config{Importer: resolver, Sizes: types.SizesFor("gc", profile.GOARCH)}
	if configuration.Sizes == nil {
		return nil, fmt.Errorf("unsupported Go architecture %q", profile.GOARCH)
	}
	c.sizes = configuration.Sizes
	pkg, err := configuration.Check(astFiles[0].Name.Name, c.fset, astFiles, c.info)
	if err != nil {
		var problem types.Error
		if errors.As(err, &problem) {
			return nil, located("go2zi.type", c.fset.Position(problem.Pos), problem.Msg)
		}
		return nil, err
	}
	for _, ref := range c.info.Uses {
		c.uses[ref]++
	}
	c.pkg, c.files = pkg, astFiles
	c.nativeInitOrder = append([]*types.Initializer(nil), c.info.InitOrder...)
	c.dependencies, _ = resolver.(*checkedSourceImporter)
	return c, nil
}

func packageImporter(fset *token.FileSet, input string, files []*ast.File, profile build.Context, tags string, info *types.Info) (types.Importer, error) {
	imports := make(map[string]bool)
	for _, file := range files {
		for _, spec := range file.Imports {
			name, _ := strconv.Unquote(spec.Path.Value)
			imports[name] = true
		}
	}
	if len(imports) == 0 {
		return nil, nil
	}
	directory, err := filepath.Abs(filepath.Dir(input))
	if err != nil {
		return nil, err
	}
	mode := "off"
	for current := directory; ; current = filepath.Dir(current) {
		if _, err := os.Stat(filepath.Join(current, "go.mod")); err == nil {
			mode = "on"
			break
		}
		if filepath.Dir(current) == current {
			break
		}
	}
	args := []string{"list", "-deps", "-export", "-json"}
	if mode == "on" {
		args = append(args, "-mod=readonly")
	}
	if tags != "" {
		args = append(args, "-tags="+tags)
	}
	var names []string
	for name := range imports {
		if name == "" || strings.HasPrefix(name, "-") {
			return nil, fmt.Errorf("invalid Go import path %q", name)
		}
		names = append(names, name)
	}
	slices.Sort(names)
	list := append(args, names...)
	environment := append(os.Environ(), "GOOS="+profile.GOOS, "GOARCH="+profile.GOARCH,
		"GO111MODULE="+mode, "GOTOOLCHAIN=local", "GOWORK=off", "GOPROXY=off", "GOSUMDB=off", "GOFLAGS=", "CGO_ENABLED=0")
	nativeSources := false
	for _, file := range files {
		nativeSources = nativeSources || sourceOf(file) == ""
	}
	cache := exportCachePath(directory, mode, list, environment)
	exports := readExportCache(cache)
	if nativeSources {
		exports = nil
	}
	sources := make(map[string]nativePackageSource)
	if exports == nil {
		ctx, cancel := context.WithTimeout(context.Background(), 2*time.Minute)
		defer cancel()
		command := exec.CommandContext(ctx, "go", list...)
		command.Dir = directory
		command.Env = environment
		var stderr bytes.Buffer
		command.Stderr = &stderr
		output, err := command.Output()
		if err != nil {
			return nil, located("go2zi.import", token.Position{}, fmt.Sprintf("Go dependency resolution failed: %v\n%s", err, strings.TrimSpace(stderr.String())))
		}
		exports = make(map[string]string)
		fixed := true
		decoder := json.NewDecoder(bytes.NewReader(output))
		for {
			var pkg nativePackageSource
			if err := decoder.Decode(&pkg); errors.Is(err, io.EOF) {
				break
			} else if err != nil {
				return nil, err
			}
			exports[pkg.ImportPath] = pkg.Export
			sources[pkg.ImportPath] = pkg
			if !pkg.Standard && (pkg.Module == nil || pkg.Module.Main || pkg.Module.Replace != nil) {
				fixed = false
			}
		}
		if fixed {
			writeExportCache(cache, exports)
		}
	}
	compiled := importer.ForCompiler(fset, "gc", func(name string) (io.ReadCloser, error) {
		file := exports[name]
		if file == "" {
			return nil, fmt.Errorf("Go build profile has no export data for %q", name)
		}
		return os.Open(file)
	})
	if nativeSources {
		return &checkedSourceImporter{compiled: compiled, packages: sources, checked: make(map[string]*types.Package), files: make(map[*types.Package][]*ast.File), initializers: make(map[*types.Package][]*types.Initializer), loading: make(map[string]bool), fset: fset, info: info, sizes: types.SizesFor("gc", profile.GOARCH)}, nil
	}
	return compiled, nil
}

func exportCachePath(directory, mode string, list, environment []string) string {
	tool, err := exec.LookPath("go")
	if err != nil {
		return ""
	}
	info, err := os.Stat(tool)
	if err != nil {
		return ""
	}
	stat, ok := info.Sys().(*syscall.Stat_t)
	base, cacheErr := os.UserCacheDir()
	if !ok || cacheErr != nil {
		return ""
	}
	hash := sha256.New()
	fmt.Fprintf(hash, "go2zi export list 1\n%q\n%d %d %d %d %d\n", tool, stat.Dev, stat.Ino, info.Size(), stat.Mtim.Nano(), stat.Ctim.Nano())
	for _, word := range list {
		fmt.Fprintf(hash, "%q\n", word)
	}
	for _, entry := range environment {
		if strings.HasPrefix(entry, "GO") || strings.HasPrefix(entry, "CGO_") || strings.HasPrefix(entry, "HOME=") || strings.HasPrefix(entry, "XDG_") {
			fmt.Fprintf(hash, "%q\n", entry)
		}
	}
	settings := os.Getenv("GOENV")
	if settings == "" {
		if config, err := os.UserConfigDir(); err == nil {
			settings = filepath.Join(config, "go", "env")
		}
	}
	if content, err := os.ReadFile(settings); err == nil {
		fmt.Fprintf(hash, "env %q\n%q\n", settings, content)
	}
	if mode == "on" {
		fmt.Fprintf(hash, "module %q\n", directory)
		for current := directory; ; current = filepath.Dir(current) {
			for _, name := range []string{"go.mod", "go.sum"} {
				if content, err := os.ReadFile(filepath.Join(current, name)); err == nil {
					fmt.Fprintf(hash, "%q\n%q\n", filepath.Join(current, name), content)
				}
			}
			if _, err := os.Stat(filepath.Join(current, "go.mod")); err == nil || filepath.Dir(current) == current {
				break
			}
		}
	}
	return filepath.Join(base, "ziran", "go2zi", hex.EncodeToString(hash.Sum(nil))+".json")
}

func readExportCache(path string) map[string]string {
	if path == "" {
		return nil
	}
	data, err := os.ReadFile(path)
	if err != nil {
		return nil
	}
	var exports map[string]string
	if json.Unmarshal(data, &exports) != nil || len(exports) == 0 {
		return nil
	}
	for _, file := range exports {
		if file == "" {
			continue
		}
		if info, err := os.Stat(file); err != nil || !info.Mode().IsRegular() {
			return nil
		}
	}
	return exports
}

func writeExportCache(path string, exports map[string]string) {
	if path == "" {
		return
	}
	data, err := json.Marshal(exports)
	if err != nil || os.MkdirAll(filepath.Dir(path), 0o700) != nil {
		return
	}
	temporary, err := os.CreateTemp(filepath.Dir(path), ".tmp-*")
	if err != nil {
		return
	}
	_, writeErr := temporary.Write(data)
	closeErr := temporary.Close()
	if writeErr != nil || closeErr != nil || os.Rename(temporary.Name(), path) != nil {
		os.Remove(temporary.Name())
	}
}

func quote(s string) string {
	// Ziran's byte escapes also preserve invalid UTF-8 Go string data.
	var b bytes.Buffer
	b.WriteByte('"')
	for i := 0; i < len(s); i++ {
		switch s[i] {
		case '\n':
			b.WriteString(`\n`)
		case '\r':
			b.WriteString(`\r`)
		case '\t':
			b.WriteString(`\t`)
		case '"', '\\':
			b.WriteByte('\\')
			b.WriteByte(s[i])
		default:
			if s[i] < 32 || s[i] >= 127 {
				fmt.Fprintf(&b, `\x%02x`, s[i])
			} else {
				b.WriteByte(s[i])
			}
		}
	}
	b.WriteByte('"')
	return b.String()
}

type positionBuffer struct {
	bytes.Buffer
	at    *token.Position
	lines []token.Position
}

func (b *positionBuffer) record(text []byte) {
	for _, value := range text {
		if value == '\n' {
			position := token.Position{}
			if b.at != nil {
				position = *b.at
			}
			b.lines = append(b.lines, position)
		}
	}
}

func (b *positionBuffer) Write(text []byte) (int, error) {
	b.record(text)
	return b.Buffer.Write(text)
}

func (b *positionBuffer) WriteString(text string) (int, error) {
	b.record([]byte(text))
	return b.Buffer.WriteString(text)
}

func (b *positionBuffer) WriteByte(value byte) error {
	b.record([]byte{value})
	return b.Buffer.WriteByte(value)
}

func writePositioned(out io.Writer, body *positionBuffer) {
	if mapped, ok := out.(*positionBuffer); ok {
		mapped.Buffer.Write(body.Bytes())
		mapped.lines = append(mapped.lines, body.lines...)
		return
	}
	out.Write(body.Bytes())
}

type moduleLines struct {
	authored string
	lines    []token.Position
}

func sourceMap(maps map[string]moduleLines, sources []string) ([]byte, error) {
	var out bytes.Buffer
	out.WriteString("ziran-sources-v4\n")
	for _, name := range sources {
		module, ok := maps[name]
		if !ok {
			continue
		}
		authored, err := filepath.Abs(module.authored)
		if err != nil {
			return nil, err
		}
		paths := map[string]int{authored: 0}
		fmt.Fprintf(&out, "%x\n%x\n0", authored, name)
		tokens := make([]string, len(module.lines))
		for index, position := range module.lines {
			if position.Line <= 0 {
				tokens[index] = "-"
				continue
			}
			path, err := filepath.Abs(position.Filename)
			if err != nil {
				return nil, err
			}
			source, seen := paths[path]
			if !seen {
				source = len(paths)
				paths[path] = source
				fmt.Fprintf(&out, " %x", path)
			}
			tokens[index] = fmt.Sprintf("%d:%d:%d", source, position.Line, position.Column)
		}
		out.WriteString("\n\n" + strings.Join(tokens, " ") + "\n\n")
	}
	return out.Bytes(), nil
}

func writeLine(out io.Writer, depth int, text string) {
	fmt.Fprintln(out, strings.Repeat("    ", depth)+text)
}
