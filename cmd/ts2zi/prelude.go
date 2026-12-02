package main

import (
	"context"
	"embed"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/bundled"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
	"github.com/microsoft/TypeScript/tsc/internal/vfs"
)

//go:embed prelude
var preludeEmbedded embed.FS

const preludeFilePrefix = "ts_prelude_"

// preludeExportRegistry records the authored declaration behind each
// validated manifest export for the owning program. Exception analysis and
// the dispatch lowerer consult it to route dispatched calls whose prelude
// function may throw through the completion machinery.
var preludeExportRegistry = struct {
	sync.Mutex
	projects map[*compiler.Program]map[string]*ast.Node
}{projects: make(map[*compiler.Program]map[string]*ast.Node)}

func preludeRecordExport(program *compiler.Program, key string, declaration *ast.Node) {
	if declaration == nil {
		return
	}
	preludeExportRegistry.Lock()
	defer preludeExportRegistry.Unlock()
	decls := preludeExportRegistry.projects[program]
	if decls == nil {
		decls = make(map[string]*ast.Node)
		preludeExportRegistry.projects[program] = decls
	}
	decls[key] = declaration
}

func preludeExportDecl(program *compiler.Program, key string) *ast.Node {
	preludeExportRegistry.Lock()
	defer preludeExportRegistry.Unlock()
	return preludeExportRegistry.projects[program][key]
}

type preludeIntrinsic struct {
	library string
	module  string
	export  string
	fixed   []string
	value   string
}

var preludeManifest = map[string]preludeIntrinsic{
	"Math.E":                    {library: "lib.es5.d.ts", value: "2.718281828459045"},
	"Math.LN10":                 {library: "lib.es5.d.ts", value: "2.302585092994046"},
	"Math.LN2":                  {library: "lib.es5.d.ts", value: "0.6931471805599453"},
	"Math.LOG2E":                {library: "lib.es5.d.ts", value: "1.4426950408889634"},
	"Math.LOG10E":               {library: "lib.es5.d.ts", value: "0.4342944819032518"},
	"Math.PI":                   {library: "lib.es5.d.ts", value: "3.141592653589793"},
	"Math.SQRT1_2":              {library: "lib.es5.d.ts", value: "0.7071067811865476"},
	"Math.SQRT2":                {library: "lib.es5.d.ts", value: "1.4142135623730951"},
	"Math.abs":                  {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathAbs"},
	"Math.acos":                 {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathAcos"},
	"Math.acosh":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathAcosh"},
	"Math.asin":                 {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathAsin"},
	"Math.asinh":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathAsinh"},
	"Math.atan":                 {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathAtan"},
	"Math.atanh":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathAtanh"},
	"Math.atan2":                {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathAtan2"},
	"Math.cbrt":                 {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathCbrt"},
	"Math.ceil":                 {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathCeil"},
	"Math.clz32":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathClz32"},
	"Math.cos":                  {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathCos"},
	"Math.cosh":                 {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathCosh"},
	"Math.exp":                  {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathExp"},
	"Math.expm1":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathExpm1"},
	"Math.floor":                {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathFloor"},
	"Math.fround":               {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathFround"},
	"Math.log":                  {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathLog"},
	"Math.log10":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathLog10"},
	"Math.log1p":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathLog1p"},
	"Math.log2":                 {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathLog2"},
	"Math.pow":                  {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathPow"},
	"Math.round":                {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathRound"},
	"Math.sign":                 {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathSign"},
	"Math.sin":                  {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathSin"},
	"Math.sinh":                 {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathSinh"},
	"Math.sqrt":                 {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathSqrt"},
	"Math.tan":                  {library: "lib.es5.d.ts", module: "ts_prelude_math", export: "MathTan"},
	"Math.tanh":                 {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathTanh"},
	"Math.trunc":                {library: "lib.es2015.core.d.ts", module: "ts_prelude_math", export: "MathTrunc"},
	"Number.prototype.toString": {library: "lib.es5.d.ts", module: "ts_prelude_number", export: "NumberToString", fixed: []string{"10"}},
	"Number.prototype.toFixed":  {library: "lib.es5.d.ts", module: "ts_prelude_number", export: "NumberToFixed", fixed: []string{"0"}},
	"String.prototype.repeat":   {library: "lib.es2015.core.d.ts", module: "ts_prelude_string", export: "StringRepeat"},
	"String.prototype.padStart": {library: "lib.es2017.string.d.ts", module: "ts_prelude_string", export: "StringPadStart", fixed: []string{"\" \"", "\" \""}},
	"String.prototype.padEnd":   {library: "lib.es2017.string.d.ts", module: "ts_prelude_string", export: "StringPadEnd", fixed: []string{"\" \"", "\" \""}},
	"parseInt":                  {library: "lib.es5.d.ts", module: "ts_prelude_number", export: "ParseInt", fixed: []string{"", "0"}},
	"parseFloat":                {library: "lib.es5.d.ts", module: "ts_prelude_number", export: "ParseFloat"},
	"JSON.stringify":            {library: "lib.es5.d.ts", module: "ts_prelude_json", export: "JSONStringifyString"},
	"JSON.stringify:string":     {library: "lib.es5.d.ts", module: "ts_prelude_json", export: "JSONStringifyString"},
	"JSON.stringify:number":     {library: "lib.es5.d.ts", module: "ts_prelude_json", export: "JSONStringifyNumber"},
	"JSON.stringify:boolean":    {library: "lib.es5.d.ts", module: "ts_prelude_json", export: "JSONStringifyBoolean"},
	"Infinity":                  {library: "lib.es5.d.ts", module: "ts_prelude_number", value: "__ts_prelude_number.JSDoubleInfinity()"},
	"NaN":                       {library: "lib.es5.d.ts", module: "ts_prelude_number", value: "__ts_prelude_number.NaNConstant()"},
	"isFinite":                  {library: "lib.es5.d.ts", module: "ts_prelude_number", export: "NumberIsFiniteGlobal"},
	"isNaN":                     {library: "lib.es5.d.ts", module: "ts_prelude_number", export: "NumberIsNaNGlobal"},
}

var preludeDirectory struct {
	sync.Once
	path string
	err  error
}

// preludeDirectoryPath materializes the embedded prelude sources once per
// process into a temporary directory so every conversion, including nested
// storage-dependency conversions, sees them as ordinary files on disk.
func preludeDirectoryPath() (string, error) {
	preludeDirectory.Do(func() {
		directory, err := os.MkdirTemp("", "ts2zi-prelude-")
		if err != nil {
			preludeDirectory.err = err
			return
		}
		entries, err := preludeEmbedded.ReadDir("prelude")
		if err == nil {
			for _, entry := range entries {
				var content []byte
				if content, err = preludeEmbedded.ReadFile("prelude/" + entry.Name()); err == nil {
					if err = os.WriteFile(filepath.Join(directory, preludeFilePrefix+entry.Name()), content, 0644); err != nil {
						break
					}
					continue
				}
				break
			}
		}
		if err != nil {
			os.RemoveAll(directory)
			preludeDirectory.err = err
			return
		}
		preludeDirectory.path = directory
	})
	return preludeDirectory.path, preludeDirectory.err
}

func preludeRoots() []tspath.RootedFilePath {
	directory, err := preludeDirectoryPath()
	if err != nil {
		return nil
	}
	entries, err := os.ReadDir(directory)
	if err != nil {
		return nil
	}
	var roots []tspath.RootedFilePath
	for _, entry := range entries {
		if !strings.HasSuffix(entry.Name(), ".ts") {
			continue
		}
		// Materialized files already carry the reserved prefix.
		root := tspath.ToRootedFilePath(filepath.ToSlash(filepath.Join(directory, entry.Name())), "")
		if _, err := os.Stat(root.AsString()); err != nil {
			continue
		}
		roots = append(roots, root)
	}
	return roots
}

// withPreludeRoots rejects authored sources and staged modules that would
// collide with the reserved injected names, then appends the materialized
// prelude sources to the conversion inputs. The file system is returned
// unchanged: the prelude lives in its own temporary directory.
func withPreludeRoots(base string, fs vfs.FS, sources []string) (vfs.FS, []string, []tspath.RootedFilePath, error) {
	roots := preludeRoots()
	if len(roots) == 0 {
		return fs, sources, nil, nil
	}
	directory, _ := preludeDirectoryPath()
	for _, source := range sources {
		if directory != "" && filepath.Dir(source) == directory {
			continue
		}
		name := filepath.Base(source)
		if strings.HasPrefix(name, preludeFilePrefix) && strings.HasSuffix(name, ".ts") {
			return fs, sources, nil, frontendError{code: "ts2zi.prelude.reserved", message: "authored sources may not use the reserved injected name: " + source}
		}
	}
	dirs := map[string]bool{base: true}
	for _, source := range sources {
		dir := filepath.Dir(source)
		if absolute, err := filepath.Abs(dir); err == nil {
			dir = absolute
		}
		dirs[dir] = true
	}
	for _, root := range roots {
		name := filepath.Base(root.AsString())
		staged := name[:len(name)-3] + ".zi"
		for dir := range dirs {
			candidate := tspath.ToRootedFilePath(filepath.ToSlash(filepath.Join(dir, staged)), "")
			if fs.FileExists(candidate) {
				return fs, sources, nil, frontendError{code: "ts2zi.prelude.reserved", message: "authored modules may not use the reserved injected name: " + candidate.AsString()}
			}
		}
	}
	with := make([]string, 0, len(sources)+len(roots))
	with = append(with, sources...)
	for _, root := range roots {
		with = append(with, root.AsString())
	}
	return fs, with, roots, nil
}

func preludeBase(project, root string) (string, error) {
	if project != "" {
		absolute, err := filepath.Abs(project)
		if err != nil {
			return "", err
		}
		return filepath.Dir(absolute), nil
	}
	absolute, err := filepath.Abs(root)
	if err != nil {
		return "", err
	}
	return absolute, nil
}

func preludeModuleNames() []string {
	entries, err := preludeEmbedded.ReadDir("prelude")
	if err != nil {
		return nil
	}
	set := make(map[string]bool)
	for _, entry := range entries {
		content, err := preludeEmbedded.ReadFile("prelude/" + entry.Name())
		if err != nil {
			continue
		}
		for _, line := range strings.Split(string(content), "\n") {
			marker := strings.LastIndex(line, "from \"")
			if marker < 0 {
				continue
			}
			rest := line[marker+6:]
			end := strings.Index(rest, "\"")
			if end < 0 {
				continue
			}
			name := rest[:end]
			if strings.HasPrefix(name, preludeFilePrefix) {
				continue
			}
			set[name] = true
		}
	}
	names := make([]string, 0, len(set))
	for name := range set {
		names = append(names, name)
	}
	sort.Strings(names)
	return names
}

func preludeNativePaths(names []string, modulePaths []string, fs vfs.FS) map[string]string {
	found := make(map[string]string, len(names))
	for _, name := range names {
		for _, modulePath := range modulePaths {
			absolute, err := filepath.Abs(filepath.Join(modulePath, name+".zi"))
			if err != nil {
				continue
			}
			path := tspath.ToRootedFilePath(filepath.ToSlash(absolute), "")
			if fs.FileExists(path) {
				found[name] = absolute
				break
			}
		}
		if _, ok := found[name]; ok {
			continue
		}
		// The standalone standard library sits beside the toolchain even when
		// no module path exposes it.
		for _, directory := range preludeStdDirectories() {
			relative := strings.TrimPrefix(name, "std/")
			if relative == name {
				continue
			}
			absolute, err := filepath.Abs(filepath.Join(directory, relative+".zi"))
			if err != nil {
				continue
			}
			path := tspath.ToRootedFilePath(filepath.ToSlash(absolute), "")
			if fs.FileExists(path) {
				found[name] = absolute
				break
			}
		}
	}
	return found
}
func preludeStdDirectories() []string {
	var directories []string
	if configured := os.Getenv("ZIRAN_STD"); configured != "" {
		directories = append(directories, configured)
	}
	if executable, err := os.Executable(); err == nil {
		base := filepath.Dir(executable)
		directories = append(directories,
			filepath.Join(base, "..", "..", "std"),
			filepath.Join(base, "..", "..", "..", "std"),
			filepath.Join(base, "..", "std"))
	}
	return directories
}

func preludeImports(roots []tspath.RootedFilePath, nativeModules map[string]string) nativeImportTable {
	if len(roots) == 0 {
		return nil
	}
	declarations := make(map[string]string, len(nativeModules))
	for declaration, module := range nativeModules {
		declarations[module] = declaration
	}
	table := make(nativeImportTable, len(roots))
	for _, root := range roots {
		entries := make(map[string]tspath.RootedFilePath, len(declarations)+len(roots))
		for module, declaration := range declarations {
			entries[module] = tspath.ToRootedFilePath(declaration, "")
		}
		for _, sibling := range roots {
			if sibling == root {
				continue
			}
			name := filepath.Base(sibling.AsString())
			name = strings.TrimSuffix(name, ".ts")
			entries[name] = sibling
		}
		table[root] = entries
	}
	return table
}

func preludeSeeds(roots []tspath.RootedFilePath, fs vfs.FS, modulePaths []string) map[discoveredImport]tspath.RootedFilePath {
	if len(roots) == 0 {
		return nil
	}
	var native map[string]string
	// A package map owns native import resolution. Let zi-api resolve these
	// imports instead of seeding a second standard library beside the tool.
	if os.Getenv("ZIRAN_PACKAGE_MAP") == "" {
		native = preludeNativePaths(preludeModuleNames(), modulePaths, fs)
	}
	seeds := make(map[discoveredImport]tspath.RootedFilePath)
	for _, root := range roots {
		for name, path := range native {
			seeds[discoveredImport{source: root, name: name}] = tspath.ToRootedFilePath(filepath.ToSlash(path), "")
		}
		for _, sibling := range roots {
			if sibling == root {
				continue
			}
			name := strings.TrimSuffix(filepath.Base(sibling.AsString()), ".ts")
			seeds[discoveredImport{source: root, name: name}] = sibling
		}
	}
	return seeds
}

func preludeBundled(check *checker.Checker, symbol *ast.Symbol) bool {
	if symbol == nil {
		return false
	}
	declarations := symbol.Declarations()
	if len(declarations) == 0 {
		return false
	}
	for _, declaration := range declarations {
		file := ast.GetSourceFileOfNode(declaration)
		if file == nil || !bundled.IsBundled(file.FileName().AsString()) {
			return false
		}
	}
	return true
}

func preludeManifestKey(key string) string {
	if index := strings.IndexByte(key, ':'); index >= 0 {
		return key[:index]
	}
	return key
}

func preludeIntrinsicSymbol(c *checker.Checker, key string) *ast.Symbol {
	name := preludeManifestKey(key)
	if owner, member, found := strings.Cut(name, ".prototype."); found {
		symbol := c.GetGlobalSymbol(owner, ast.SymbolFlagsInterface, nil)
		if symbol == nil {
			return nil
		}
		return c.GetPropertyOfType(c.GetDeclaredTypeOfSymbol(symbol), member)
	}
	if owner, member, found := strings.Cut(name, "."); found {
		symbol := c.GetGlobalSymbol(owner, ast.SymbolFlagsVariable, nil)
		if symbol == nil {
			return nil
		}
		return c.GetPropertyOfType(c.GetTypeOfSymbol(symbol), member)
	}
	return c.GetGlobalSymbol(name, ast.SymbolFlagsFunction|ast.SymbolFlagsVariable, nil)
}

func preludeExportSymbol(c *checker.Checker, location *ast.Node, export string) *ast.Symbol {
	return c.ResolveName(export, location, ast.SymbolFlagsFunction|ast.SymbolFlagsVariable, false)
}

func preludeMatchingSignatures(c *checker.Checker, t *checker.Type, count int) []*checker.Signature {
	var found []*checker.Signature
	for _, signature := range c.GetSignaturesOfType(t, checker.SignatureKindCall) {
		expansions := c.GetExpandedParameters(signature, true)
		if len(expansions) > 0 && len(expansions[0]) == count {
			found = append(found, signature)
		}
	}
	return found
}

func preludeValidateEntry(c *checker.Checker, location *ast.Node, key string, entry preludeIntrinsic, decls map[string]*ast.Node) error {
	intrinsic := preludeIntrinsicSymbol(c, key)
	if intrinsic == nil {
		return frontendError{code: "ts2zi.prelude.manifest", message: "the checked manifest names an unknown default-library symbol: " + preludeManifestKey(key)}
	}
	if !preludeBundled(c, intrinsic) {
		return frontendError{code: "ts2zi.prelude.manifest", message: "the manifest symbol is not a bundled default-library declaration: " + preludeManifestKey(key)}
	}
	matched := false
	for _, declaration := range intrinsic.Declarations() {
		file := ast.GetSourceFileOfNode(declaration)
		if file != nil && strings.HasSuffix(file.FileName().AsString(), entry.library) {
			matched = true
		}
	}
	if !matched {
		return frontendError{code: "ts2zi.prelude.manifest", message: entry.library + " does not declare " + preludeManifestKey(key)}
	}
	intrinsicType := c.GetTypeOfSymbol(intrinsic)
	if entry.value != "" {
		if intrinsicType.Flags()&checker.TypeFlagsNumberLike == 0 {
			return frontendError{code: "ts2zi.prelude.manifest", message: "the manifest constant must be a number: " + preludeManifestKey(key)}
		}
		return nil
	}
	symbol := preludeExportSymbol(c, location, entry.export)
	if symbol == nil {
		return frontendError{code: "ts2zi.prelude.manifest", message: "the prelude does not export " + entry.export + " for " + preludeManifestKey(key)}
	}
	exports := c.GetSignaturesOfType(c.GetTypeOfSymbol(symbol), checker.SignatureKindCall)
	if len(exports) != 1 {
		return frontendError{code: "ts2zi.prelude.manifest", message: "the prelude export " + entry.export + " must declare one signature"}
	}
	exportExpansions := c.GetExpandedParameters(exports[0], true)
	if len(exportExpansions) == 0 {
		return frontendError{code: "ts2zi.prelude.manifest", message: "the prelude export " + entry.export + " has no callable parameters"}
	}
	exportParameters := exportExpansions[0]
	count := len(exportParameters)
	// Prototype entries lower to exports that take the receiver as a leading
	// parameter; JSON.stringify dispatch exports take only the value because
	// the replacer and space arguments are optional extras.
	prototype := strings.Contains(preludeManifestKey(key), ".prototype.")
	stringify := strings.HasPrefix(preludeManifestKey(key), "JSON.stringify")
	var candidates []*checker.Signature
	skip := 0
	if prototype {
		skip = 1
		candidates = preludeMatchingSignatures(c, intrinsicType, count-skip)
	} else if stringify {
		for _, signature := range c.GetSignaturesOfType(intrinsicType, checker.SignatureKindCall) {
			expansions := c.GetExpandedParameters(signature, true)
			if len(expansions) == 0 {
				continue
			}
			parameters := expansions[0]
			if len(parameters) < 1 || len(parameters) < count {
				continue
			}
			optional := true
			for index := 1; index < len(parameters); index++ {
				if declaration := parameters[index].ValueDeclaration(); declaration == nil || !c.IsOptionalParameter(declaration) {
					optional = false
				}
			}
			if optional {
				candidates = append(candidates, signature)
			}
		}
	} else {
		candidates = preludeMatchingSignatures(c, intrinsicType, count)
	}
	if len(candidates) == 0 {
		return frontendError{code: "ts2zi.prelude.manifest", message: "no default-library signature of " + preludeManifestKey(key) + " has " + itoa(count-skip) + " parameters (export " + entry.export + " has " + itoa(len(exportParameters)) + ")"}
	}
	for _, signature := range candidates {
		sigExpansions := c.GetExpandedParameters(signature, true)
		if len(sigExpansions) == 0 {
			continue
		}
		parameters := sigExpansions[0]
		same := c.IsTypeAssignableTo(c.GetReturnTypeOfSignature(exports[0]), c.GetReturnTypeOfSignature(signature)) &&
			c.IsTypeAssignableTo(c.GetReturnTypeOfSignature(signature), c.GetReturnTypeOfSignature(exports[0]))
		for index := 0; index+skip < len(exportParameters) && index < len(parameters); index++ {
			left := paramDeclaredType(c, parameters[index])
			right := paramDeclaredType(c, exportParameters[index+skip])
			same = same && c.IsTypeAssignableTo(left, right) && c.IsTypeAssignableTo(right, left)
		}
		if same {
			if declaration := symbol.ValueDeclaration(); declaration != nil {
				decls[key] = declaration
			}
			return nil
		}
	}
	return frontendError{code: "ts2zi.prelude.manifest", message: "the prelude export " + entry.export + " does not implement the checked signature of " + preludeManifestKey(key)}
}

func itoa(value int) string {
	digits := ""
	if value == 0 {
		return "0"
	}
	for value > 0 {
		digits = string(rune('0'+value%10)) + digits
		value /= 10
	}
	return digits
}

func paramDeclaredType(c *checker.Checker, symbol *ast.Symbol) *checker.Type {
	if declaration := symbol.ValueDeclaration(); declaration != nil && declaration.Kind == ast.KindParameter {
		if param := declaration.AsParameterDeclaration(); param.Type != nil {
			return c.GetTypeFromTypeNode(param.Type)
		}
	}
	return c.GetTypeOfSymbol(symbol)
}

func preludeValidate(ctx context.Context, program *compiler.Program, roots []tspath.RootedFilePath) error {
	if len(roots) == 0 {
		return nil
	}
	files := make(map[string]*ast.SourceFile, len(roots))
	for _, root := range roots {
		if candidate := program.GetSourceFile(root); candidate != nil {
			files[strings.TrimSuffix(filepath.Base(root.AsString()), ".ts")] = candidate
		}
	}
	if len(files) == 0 {
		return frontendError{code: "ts2zi.prelude.roots", message: "the prelude roots are missing from the checked program"}
	}
	decls := make(map[string]*ast.Node, len(preludeManifest))
	for key, entry := range preludeManifest {
		file := files[entry.module]
		if file == nil {
			for _, candidate := range files {
				file = candidate
				break
			}
		}
		c, done := program.GetTypeCheckerForFile(ctx, file)
		if err := preludeValidateEntry(c, file.AsNode(), key, entry, decls); err != nil {
			done()
			return err
		}
		done()
	}
	preludeExportRegistry.Lock()
	preludeExportRegistry.projects[program] = decls
	preludeExportRegistry.Unlock()
	return nil
}

func preludeLookup(key string) (preludeIntrinsic, bool) {
	entry, ok := preludeManifest[key]
	return entry, ok
}

func (l *lowerer) preludeImport(module string, span sourceSpan) string {
	if l.preludeAliases == nil {
		l.preludeAliases = make(map[string]string)
	}
	if qualifier := l.preludeAliases[module]; qualifier != "" {
		return qualifier
	}
	qualifier := "__ts_prelude_" + strings.TrimPrefix(module, preludeFilePrefix)
	l.preludeAliases[module] = qualifier
	l.aliases = append(l.aliases, emittedAlias{lines: []emittedLine{{span, qualifier + " :: #import " + quoteZiran(module) + ";"}}})
	return qualifier
}

func (l *lowerer) preludeEntry(node *ast.Node) (preludeIntrinsic, string, bool) {
	if l.globals == "" || node == nil {
		return preludeIntrinsic{}, "", false
	}
	return preludeEntryAt(l.check, node)
}

func preludeEntryAt(check *checker.Checker, node *ast.Node) (preludeIntrinsic, string, bool) {
	if node == nil {
		return preludeIntrinsic{}, "", false
	}
	switch node.Kind {
	case ast.KindIdentifier:
		symbol := check.GetSymbolAtLocation(node)
		if !preludeBundled(check, symbol) {
			return preludeIntrinsic{}, "", false
		}
		entry, ok := preludeLookup(symbol.Name())
		return entry, symbol.Name(), ok
	case ast.KindPropertyAccessExpression:
		access := node.AsPropertyAccessExpression()
		if access.QuestionDotToken != nil {
			return preludeIntrinsic{}, "", false
		}
		symbol := check.GetSymbolAtLocation(access.Name())
		if !preludeBundled(check, symbol) {
			return preludeIntrinsic{}, "", false
		}
		member := symbol.Name()
		owner := check.GetSymbolAtLocation(access.Expression)
		if owner != nil && preludeBundled(check, owner) {
			entry, ok := preludeLookup(owner.Name() + "." + member)
			return entry, owner.Name() + "." + member, ok
		}
		flags := check.GetTypeAtLocation(access.Expression).Flags()
		if flags&checker.TypeFlagsNumberLike != 0 {
			entry, ok := preludeLookup("Number.prototype." + member)
			return entry, "Number.prototype." + member, ok
		}
		if flags&checker.TypeFlagsStringLike != 0 {
			entry, ok := preludeLookup("String.prototype." + member)
			return entry, "String.prototype." + member, ok
		}
	}
	return preludeIntrinsic{}, "", false
}

// preludeDispatchCall resolves the manifest entry that lowers a call node,
// including the JSON.stringify value-selection branch shared by the dispatch
// lowerer and the exception seams.

func preludeUnionJSONKind(check *checker.Checker, argument *ast.Node) string {
	typ := check.GetTypeAtLocation(argument)
	if !typ.IsUnion() {
		return ""
	}
	kind := ""
	for _, part := range typ.Types() {
		flags := part.Flags()
		switch {
		case flags&checker.TypeFlagsStringLike != 0:
			if kind == "" {
				kind = "string"
			}
		case flags&checker.TypeFlagsNumberLike != 0:
			if kind == "" {
				kind = "number"
			}
		case flags&checker.TypeFlagsBooleanLike != 0:
			if kind == "" {
				kind = "boolean"
			}
		}
	}
	return kind
}

func preludeDispatchCall(check *checker.Checker, call *ast.Node) (preludeIntrinsic, string, bool) {
	if call == nil || call.Kind != ast.KindCallExpression {
		return preludeIntrinsic{}, "", false
	}
	entry, key, ok := preludeEntryAt(check, call.Expression())
	if !ok {
		return preludeIntrinsic{}, "", false
	}
	if strings.HasPrefix(key, "JSON.stringify") {
		if len(call.Arguments()) != 1 {
			return preludeIntrinsic{}, "", false
		}
		argument := call.Arguments()[0]
		switch {
		case argument.Kind == ast.KindNullKeyword:
			return entry, key, true
		case argument.Kind == ast.KindStringLiteral, argument.Kind == ast.KindNoSubstitutionTemplateLiteral:
			entry, ok = preludeLookup("JSON.stringify:string")
			key = "JSON.stringify:string"
		case check.GetTypeAtLocation(argument).Flags()&checker.TypeFlagsStringLike != 0:
			entry, ok = preludeLookup("JSON.stringify:string")
			key = "JSON.stringify:string"
		case check.GetTypeAtLocation(argument).Flags()&checker.TypeFlagsNumberLike != 0:
			entry, ok = preludeLookup("JSON.stringify:number")
			key = "JSON.stringify:number"
		case check.GetTypeAtLocation(argument).Flags()&checker.TypeFlagsBooleanLike != 0:
			entry, ok = preludeLookup("JSON.stringify:boolean")
			key = "JSON.stringify:boolean"
		default:
			kind := preludeUnionJSONKind(check, argument)
			if kind == "" {
				return preludeIntrinsic{}, "", false
			}
			entry, ok = preludeLookup("JSON.stringify:" + kind)
			if !ok {
				return preludeIntrinsic{}, "", false
			}
			key = "JSON.stringify:" + kind
		}
		if !ok {
			return preludeIntrinsic{}, "", false
		}
	}
	return entry, key, true
}

func preludeThrowingAnalysis(program *compiler.Program, check *checker.Checker, call *ast.Node) *ast.Node {
	_, key, ok := preludeDispatchCall(check, call)
	if !ok {
		return nil
	}
	return preludeExportDecl(program, key)
}

func preludeThrowingCalleeDispatch(l *lowerer, call *ast.Node) *ast.Node {
	_, key, ok := preludeDispatchCall(l.check, call)
	if !ok {
		return nil
	}
	decl := preludeExportDecl(l.program, key)
	if decl == nil || !l.exceptions.throwing[decl] {
		return nil
	}
	return decl
}

func init() {
	externalThrowingCall = preludeThrowingAnalysis
	externalThrowingCallee = preludeThrowingCalleeDispatch
}

func (l *lowerer) preludeValue(entry preludeIntrinsic, span sourceSpan) string {
	if entry.module != "" {
		l.preludeImport(entry.module, span)
	}
	return entry.value
}

func (l *lowerer) lowerPreludeCall(node *ast.Node) (string, bool) {
	if l.err != nil {
		return "", false
	}
	entry, key, ok := preludeDispatchCall(l.check, node)
	if !ok {
		return "", false
	}
	if key == "JSON.stringify" {
		return quoteZiran("null"), true
	}
	span := l.span(node)
	qualifier := l.preludeImport(entry.module, span)
	var arguments []string
	if strings.Contains(key, ".prototype.") {
		arguments = append(arguments, l.expression(unwrapParens(node.Expression()).AsPropertyAccessExpression().Expression))
	}
	for _, argument := range node.Arguments() {
		arguments = append(arguments, l.expression(argument))
	}
	for index := len(node.Arguments()); index < len(entry.fixed); index++ {
		if entry.fixed[index] == "$length" {
			lengthKey, ok := preludeLookup("String.prototype.length")
			if !ok {
				return "", false
			}
			lengthModule := l.preludeImport(lengthKey.module, span)
			arguments = append(arguments, lengthModule+"."+lengthKey.export+"("+arguments[0]+")")
			continue
		}
		arguments = append(arguments, entry.fixed[index])
	}
	if decl := preludeExportDecl(l.program, key); decl != nil && l.exceptions.throwing[decl] {
		if l.handler == nil || l.handler.current != node {
			return l.fail(node, "lower.exceptions.call_position", "a call that may throw requires a statement-level evaluation point"), true
		}
		l.handler.status = true
		arguments = append([]string{"*__ts_status"}, arguments...)
	}
	return qualifier + "." + entry.export + "(" + strings.Join(arguments, ", ") + ")", true
}

func (l *lowerer) lowerPreludeRead(node *ast.Node) (string, bool) {
	if l.err != nil {
		return "", false
	}
	if node.Kind == ast.KindIdentifier {
		symbol := l.check.GetSymbolAtLocation(node)
		if !preludeBundled(l.check, symbol) {
			return "", false
		}
		entry, ok := preludeLookup(symbol.Name())
		if !ok || entry.value == "" {
			return "", false
		}
		return l.preludeValue(entry, l.span(node)), true
	}
	entry, _, ok := l.preludeEntry(node)
	if !ok {
		return "", false
	}
	if entry.value != "" {
		return l.preludeValue(entry, l.span(node)), true
	}
	call := node.AsPropertyAccessExpression()
	span := l.span(node)
	qualifier := l.preludeImport(entry.module, span)
	receiver := l.expression(call.Expression)
	return qualifier + "." + entry.export + "(" + receiver + ")", true
}

// preludeInjectedSources returns the subset of sources that live in the
// materialized prelude directory, so project configuration keeps authored
// tsconfig file lists instead of replacing them with injected names.
func preludeInjectedSources(sources []string) map[string]bool {
	directory, _ := preludeDirectoryPath()
	if directory == "" {
		return nil
	}
	var set map[string]bool
	for _, source := range sources {
		if filepath.Dir(source) == directory {
			if set == nil {
				set = make(map[string]bool)
			}
			set[source] = true
		}
	}
	return set
}

func (l *lowerer) preludeNativeTextCall(node *ast.Node) (string, bool) {
	if l.nativeText || preludeInjectedSources([]string{l.file.FileName().AsString()}) == nil {
		return "", false
	}
	call := node.AsCallExpression()
	if call.Expression.Kind != ast.KindIdentifier || len(call.Arguments.Nodes) != 1 {
		return "", false
	}
	symbol := l.check.GetSymbolAtLocation(call.Expression)
	if symbol == nil {
		return "", false
	}
	imported := l.imports[symbol]
	argument := call.Arguments.Nodes[0]
	switch {
	case strings.HasSuffix(imported, ".TextDetach"):
		return l.expression(argument), true
	case strings.HasSuffix(imported, ".Upper") && scalarKinds(l.check.GetTypeAtLocation(argument)) == scalarString:
		return l.closuresOperation("NativeUpper") + "(" + l.expression(argument) + ")", true
	case strings.HasSuffix(imported, ".Lower") && scalarKinds(l.check.GetTypeAtLocation(argument)) == scalarString:
		return l.closuresOperation("NativeLower") + "(" + l.expression(argument) + ")", true
	}
	return "", false
}

// preludeStandaloneStdPath returns the standard-library directory the prelude
// seeds resolved from when no module path exposes them, so projection and
// checker subprocesses see those files inside their package graph. It returns
// an empty string when module paths already cover every prelude name.
func preludeStandaloneStdPath(fs vfs.FS, modulePaths []string) string {
	for _, name := range preludeModuleNames() {
		resolved := false
		for _, modulePath := range modulePaths {
			absolute, err := filepath.Abs(filepath.Join(modulePath, name+".zi"))
			if err == nil && fs.FileExists(tspath.ToRootedFilePath(filepath.ToSlash(absolute), "")) {
				resolved = true
				break
			}
		}
		if resolved {
			continue
		}
		relative := strings.TrimPrefix(name, "std/")
		if relative == name {
			continue
		}
		for _, directory := range preludeStdDirectories() {
			absolute, err := filepath.Abs(filepath.Join(directory, relative+".zi"))
			if err == nil && fs.FileExists(tspath.ToRootedFilePath(filepath.ToSlash(absolute), "")) {
				return directory
			}
		}
	}
	return ""
}

// preludeAdjacentAPITool returns the zi-api executable installed beside the
// running ts2zi, or an empty string when it is not present.
func preludeAdjacentAPITool() string {
	executable, err := os.Executable()
	if err != nil {
		return ""
	}
	if resolved, err := filepath.EvalSymlinks(executable); err == nil {
		executable = resolved
	}
	candidate := filepath.Join(filepath.Dir(executable), "zi-api")
	info, err := os.Stat(candidate)
	if err != nil || info.IsDir() {
		return ""
	}
	return candidate
}

// declarePreludeStdPackage appends package-map ownership rows for the
// standard-library directory the prelude seeds resolved to. Discovery,
// projection and checker subprocesses read the same map and reject sources
// without a package owner, so a standalone std directory needs rows whenever
// a package map is active. Directories an existing package root already
// covers are left untouched.
func declarePreludeStdPackage(fs vfs.FS, modulePaths []string) {
	mapPath := os.Getenv("ZIRAN_PACKAGE_MAP")
	if mapPath == "" {
		return
	}
	data, err := os.ReadFile(mapPath)
	if err != nil {
		return
	}
	original := string(data)
	for _, line := range strings.Split(original, "\n") {
		fields := strings.Split(line, "\t")
		if len(fields) == 3 && fields[0] == "P" && fields[1] == "std" {
			return
		}
	}
	native := preludeNativePaths(preludeModuleNames(), modulePaths, fs)
	directories := make(map[string][]string)
	for _, name := range preludeModuleNames() {
		path, ok := native[name]
		if !ok {
			continue
		}
		relative := strings.TrimPrefix(name, "std/")
		if relative == name {
			continue
		}
		directory := filepath.Dir(path)
		directories[directory] = append(directories[directory], relative)
	}
	if len(directories) == 0 {
		return
	}
	block := ""
	found := make([]string, 0, len(directories))
	for directory := range directories {
		found = append(found, directory)
	}
	sort.Strings(found)
	for _, directory := range found {
		if packageMapCovers(original, filepath.ToSlash(directory)) {
			continue
		}
		block += "P\tstd\t" + filepath.ToSlash(directory) + "\n"
		// Every module the directory provides needs an identity row, including
		// ones prelude imports reach only transitively.
		entries, err := os.ReadDir(directory)
		if err != nil {
			continue
		}
		names := make([]string, 0, len(entries))
		for _, entry := range entries {
			if entry.IsDir() || !strings.HasSuffix(entry.Name(), ".zi") {
				continue
			}
			names = append(names, strings.TrimSuffix(entry.Name(), ".zi"))
		}
		sort.Strings(names)
		for _, name := range names {
			block += "M\tstd\t" + name + "\t" + filepath.ToSlash(filepath.Join(directory, name+".zi")) + "\n"
		}
	}
	if block == "" {
		return
	}
	missing := missingRows(original, block)
	if missing == "" {
		return
	}
	file, err := os.OpenFile(mapPath, os.O_APPEND|os.O_WRONLY, 0644)
	if err != nil {
		return
	}
	defer file.Close()
	if len(original) > 0 && original[len(original)-1] != 10 {
		file.WriteString("\n")
	}
	file.WriteString(missing)
}

// packageMapCovers reports whether text already declares a package root at
// or above directory.
func packageMapCovers(text string, directory string) bool {
	directory = strings.TrimSuffix(directory, "/")
	for _, line := range strings.Split(text, "\n") {
		fields := strings.Split(line, "\t")
		if len(fields) != 3 || fields[0] != "P" {
			continue
		}
		root := strings.TrimSuffix(filepath.ToSlash(fields[2]), "/")
		if root == directory || strings.HasPrefix(directory, root+"/") {
			return true
		}
	}
	return false
}
