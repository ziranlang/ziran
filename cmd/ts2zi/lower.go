package main

import (
	"context"
	"crypto/sha256"
	"fmt"
	"math"
	"path/filepath"
	"slices"
	"strconv"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/astnav"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/jsnum"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
)

type moduleOutput struct {
	Source       string       `json:"source"`
	Path         string       `json:"path"`
	Lines        []sourceSpan `json:"lines"`
	injected     bool         `json:"-"`
	text         string
	companions   []moduleOutput
	loadOnly     bool
	imports      []importPosition
	pointerViews []functionPointerViews
	bootLine     int
	bootByte     int
}

type functionPointerViews struct {
	name    string
	storage string
}

type importPosition struct {
	generatedLine int
	authoredLine  int
	authoredCol   int
}

type lowerer struct {
	aliases              []emittedAlias
	recordAliases        map[string]int
	procedureAliases     map[string]int
	activeRecords        map[*ast.Symbol]bool
	projectRecords       map[*ast.Node]string
	bodies               [][]emittedLine
	body                 *[]emittedLine
	core                 coreState
	steps                []loopStep
	rewrites             sourceRewrites
	file                 *ast.SourceFile
	check                *checker.Checker
	program              *compiler.Program
	outputs              map[tspath.RootedFilePath]string
	nativeModules        map[string]string
	imports              map[*ast.Symbol]string
	bindings             map[*ast.Symbol]string
	programExports       map[*ast.Node]programExport
	scalarOverloads      map[*ast.Node]scalarOverload
	overloadFiles        map[*ast.Node]overloadFile
	overloadLoads        map[int]overloadLoad
	overloadCaller       *ast.Node
	companionText        *strings.Builder
	overloadImportSerial int
	overloadOpens        map[*ast.Node]overloadOpen
	overloadOpenViews    map[*ast.Node]*ast.Node
	overloadNames        map[*ast.Symbol]string
	overloadPackageRoots []overloadPackageRoot
	overloadPackagesRead bool
	zeroFactories        map[string]string
	used                 map[string]bool
	globals              string
	nativeText           bool
	roundTrip            bool
	roundTripShifts      map[*ast.Node]bool
	stringLiterals       map[string]string
	stringUnits          []uint16
	stringIndex          bool
	managed              *managedProject
	frame                *managedFrame
	optionalFields       bool
	optionalBindings     map[*ast.Symbol]bool
	scalarValues         bool
	result               *checker.Type
	exceptions           *exceptionProject
	handler              *exceptionFunction
	genericTypes         map[*ast.Symbol]bool
	genericInputs        bool
	output               *moduleOutput
	text                 strings.Builder
	err                  error
	closurePlans         map[*ast.Node]*closurePlan
	closureScopes        map[*ast.Node]*closureScope
	symbolClosures       map[*ast.Symbol]*closureScope
	capturedSymbols      map[*ast.Symbol]*bindingCell
	capturedCells        map[*ast.Symbol]int
	assignedSymbols      map[*ast.Symbol]bool
	closurePlansCount    int
	closureRootCount     int
	closureValues        bool
	preludeAliases       map[string]string
	moduleLexicalCells   bool
	declaredArray        *ast.Node
	plainContext         bool
	nativeCompletions    bool
	numericArrays        bool
	asyncValues          bool
	async                *asyncActivation
	closureStages        int
	closureDefer         bool
	closureStack         []*closureScope
	closureEntry         *closurePlan
	closurePending       []emittedLine
	closureMainBuffer    []emittedLine
	closureEnvPlans      []*closurePlan
	closureIdentityPlans map[*ast.Symbol]*closurePlan
	closureIdentityOrder []closureIdentityEntry
	functionDeclarations map[*ast.Symbol]*ast.Node
	closureMainNode      *ast.Node
	closureMainName      string
	classes              []*classPlan
	classPlans           map[*ast.Node]*classPlan
	entryModule          tspath.RootedFilePath
	entryName            string
}

type emittedLine struct {
	span sourceSpan
	text string
}

type emittedAlias struct {
	lines  []emittedLine
	public bool
}

func lowerProject(ctx context.Context, program *compiler.Program, globals string, nativeModules map[string]string, rewrites sourceRewrites, entries []string, preludeRoots []tspath.RootedFilePath) ([]moduleOutput, error) {
	var files []*ast.SourceFile
	paths := make(map[tspath.RootedFilePath]string)
	used := make(map[string]tspath.RootedFilePath)
	// Prelude modules are implementation details injected for every program;
	// they must not turn a managed-text program into a native-text program,
	// and authored files are never mistaken for them (exact identity only).
	// They also stay outside the shared source root and stage under their own
	// flat output names so plain imports resolve from every module directory.
	injected := make(map[tspath.RootedFilePath]bool, len(preludeRoots))
	for _, preludeRoot := range preludeRoots {
		injected[preludeRoot] = true
	}
	root := program.GetCurrentDirectory().AsString()
	for _, file := range program.GetSourceFiles() {
		if file.IsDeclarationFile {
			continue
		}
		if injected[file.FileName()] {
			continue
		}
		for {
			path, err := filepath.Rel(root, file.FileName().AsString())
			if err != nil {
				return nil, frontendError{nodeSpan(file, file.AsNode()), "ts2zi.module.root", err.Error()}
			}
			if filepath.IsLocal(path) {
				break
			}
			parent := filepath.Dir(root)
			if parent == root {
				return nil, frontendError{nodeSpan(file, file.AsNode()), "ts2zi.module.root", "no common source root for checked modules"}
			}
			root = parent
		}
	}
	for _, file := range program.GetSourceFiles() {
		if file.IsDeclarationFile {
			continue
		}
		path, err := filepath.Rel(root, file.FileName().AsString())
		if err != nil || (!filepath.IsLocal(path) && !injected[file.FileName()]) {
			return nil, frontendError{nodeSpan(file, file.AsNode()), "ts2zi.module.root", "module is outside the tsconfig directory"}
		}
		if injected[file.FileName()] {
			path = filepath.Base(file.FileName().AsString())
		}
		ext := filepath.Ext(path)
		if ext != ".ts" && ext != ".tsx" && ext != ".mts" && ext != ".cts" {
			return nil, frontendError{nodeSpan(file, file.AsNode()), "ts2zi.module.source", "source extension has no native lowering: " + ext}
		}
		path = filepath.ToSlash(strings.TrimSuffix(path, ext) + ".zi")
		if previous := used[path]; previous != "" {
			return nil, frontendError{nodeSpan(file, file.AsNode()), "ts2zi.module.collision", "output also belongs to " + previous.AsString()}
		}
		used[path] = file.FileName()
		paths[file.FileName()] = path
		files = append(files, file)
	}
	slices.SortFunc(files, func(a, b *ast.SourceFile) int { return a.FileName().Compare(b.FileName()) })
	userFiles := make([]*ast.SourceFile, 0, len(files))
	for _, file := range files {
		if injected[file.FileName()] {
			continue
		}
		userFiles = append(userFiles, file)
	}
	fullFiles := files
	nativeText := usesNativeText(ctx, program, userFiles, globals, nativeModules)
	entryModule, entryName := tspath.RootedFilePath(""), ""
	for _, entry := range entries {
		module, name, ok := strings.Cut(entry, ":")
		if !ok {
			continue
		}
		for source, path := range paths {
			if strings.TrimSuffix(path, ".zi") == module {
				entryModule = source
				entryName = name
				break
			}
		}
		if entryModule != "" {
			break
		}
	}
	var stringUnits []uint16
	var managed *managedProject
	if !nativeText {
		stringUnits = projectStringUnits(files)
		managed = discoverManaged(ctx, program, userFiles, paths, entries)
	}
	if managed != nil {
		// Managed programs keep the native-world prelude out of the module
		// set: its authored forms only exist for the native lowering, so
		// staging it there would fail the shared module check.
		files = userFiles
	}
	plan := planModules(ctx, program, files, paths)
	var bridges map[*ast.Node]bool
	var importedBindings map[*ast.Node]*ast.Node
	var closureFiles map[tspath.RootedFilePath]bool
	if !nativeText {
		var err error
		closureFiles, importedBindings, bridges, err = discoverClosureBridges(ctx, program, files, rewrites, globals, managed, entryModule, entryName, plan.cycleReachable)
		if err != nil {
			return nil, err
		}
	}
	registerExceptions(program, analyzeExceptions(ctx, program, fullFiles, paths, entries, bridges))
	defer releaseExceptions(program)
	converted := make(map[tspath.RootedFilePath]moduleOutput, len(files))
	inProgress := make(map[tspath.RootedFilePath]bool)
	projectRecords := make(map[*ast.Node]string)
	plan.closures = closureFiles
	plan.bindings = importedBindings
	plan.orderModules(files, nativeText)
	if len(entries) == 1 && closureFiles[entryModule] {
		plan.entry = entryModule
	} else if len(entries) == 1 {
		for node := range exceptionsFor(program).entries {
			file := ast.GetSourceFileOfNode(node)
			module, _, _ := strings.Cut(entries[0], ":")
			if strings.TrimSuffix(paths[file.FileName()], ".zi") == module {
				plan.entry = file.FileName()
				break
			}
		}
	}
	var lower func(*ast.SourceFile) error
	lower = func(file *ast.SourceFile) error {
		path := file.FileName()
		if converted[path].Path != "" || inProgress[path] {
			return nil
		}
		inProgress[path] = true
		defer delete(inProgress, path)
		for _, node := range file.Statements.Nodes {
			if node.Kind != ast.KindImportDeclaration {
				continue
			}
			resolution := program.GetResolvedModuleFromModuleSpecifier(file, node.AsImportDeclaration().ModuleSpecifier)
			if from := resolution.ResolvedFileName; resolution.IsResolved() && paths[from] != "" {
				if err := lower(program.GetSourceFile(from)); err != nil {
					return err
				}
			}
		}
		output, err := lowerModule(ctx, program, file, paths, globals, nativeText, stringUnits, nativeModules, rewrites, projectRecords, managed, entryModule, entryName, plan)
		if err != nil {
			return err
		}
		output.injected = injected[path]
		converted[path] = output
		return nil
	}
	outputs := make([]moduleOutput, 0, len(files))
	for _, file := range files {
		if err := lower(file); err != nil {
			return nil, err
		}
		outputs = append(outputs, converted[file.FileName()])
	}
	for _, output := range outputs {
		for _, companion := range output.companions {
			if previous := used[companion.Path]; previous != "" {
				return nil, frontendError{code: "contract.overload_file", message: "overload companion path also belongs to " + previous.AsString()}
			}
			used[companion.Path] = tspath.RootedFilePath(output.Source)
		}
	}
	plan.addDiagnostics(outputs, exceptionsFor(program), rewrites)
	return outputs, nil
}

func lowerModule(ctx context.Context, program *compiler.Program, file *ast.SourceFile, paths map[tspath.RootedFilePath]string, globals string, nativeText bool, stringUnits []uint16, nativeModules map[string]string, rewrites sourceRewrites, projectRecords map[*ast.Node]string, managed *managedProject, entryModule tspath.RootedFilePath, entryName string, plan *modulePlan) (moduleOutput, error) {
	output := moduleOutput{Source: file.FileName().AsString(), Path: paths[file.FileName()]}
	c, done := program.GetTypeCheckerForFile(ctx, file)
	defer done()
	l := lowerer{
		rewrites: rewrites, file: file, check: c, program: program, outputs: paths, nativeModules: nativeModules,
		imports: make(map[*ast.Symbol]string), bindings: make(map[*ast.Symbol]string), used: make(map[string]bool),
		recordAliases: make(map[string]int), activeRecords: make(map[*ast.Symbol]bool), projectRecords: projectRecords,
		globals: globals, nativeText: nativeText, roundTrip: slices.ContainsFunc(file.Statements.Nodes, roundTripDeclaration), stringUnits: stringUnits, managed: managed, exceptions: exceptionsFor(program), output: &output,
		entryModule: entryModule, entryName: entryName, core: coreState{plan: plan},
	}
	l.nativeCompletions = len(l.exceptions.nativeDivisions) != 0
	if nativeText && plan.cycleReachable[file.FileName()] {
		l.checkNativeCycle()
		if l.err != nil {
			return moduleOutput{}, l.err
		}
	}
	if !nativeText {
		l.closureValues = plan.closures[file.FileName()]
		l.analyzeClosureModule()
	}
	l.beginCore(file)
	l.collectRoundTripShifts()
	l.collectOverloadOpens()
	l.collectProgramExports()
	l.collectOverloadFiles()
	l.collectScalarOverloads()
	if l.err != nil {
		return moduleOutput{}, l.err
	}
	var fragmentText strings.Builder
	var fragment moduleOutput
	var fragments map[*ast.Node]moduleOutput
	var declarationOrder []*ast.Node
	if len(l.overloadFiles) != 0 || len(l.overloadLoads) != 0 {
		fragments = make(map[*ast.Node]moduleOutput)
	}
	beginFragment := func() {
		if fragments != nil {
			fragment = moduleOutput{}
			l.companionText, l.output = &fragmentText, &fragment
		}
	}
	endFragment := func(node *ast.Node) {
		if fragments != nil {
			fragment.text = fragmentText.String()
			fragments[node] = fragment
			fragmentText.Reset()
			l.companionText, l.output = nil, &output
			declarationOrder = append(declarationOrder, node)
		}
	}
	for _, node := range file.Statements.Nodes {
		if node.Kind == ast.KindImportDeclaration {
			beginFragment()
			l.lowerImport(node, nativeModules)
			endFragment(node)
		}
	}
	if l.closureValues {
		l.prepareClosureModuleBindings()
		l.emitClosureModulePrelude()
		l.emitClosureDeclarations()
	}
	if !l.closureValues && !nativeText && l.managed == nil && fileNeedsPlainContext(file) {
		l.plainContext = true
		l.emitPlainContextPrelude()
	}
	l.emitClassEntries()
	for _, node := range file.Statements.Nodes {
		if node.Kind == ast.KindImportDeclaration || l.roundTrip && (roundTripDeclaration(node) || roundTripIntegerAlias(node) || l.roundTripShifts[node]) {
			continue
		}
		if node.Kind == ast.KindTypeAliasDeclaration && (l.valueTagged(l.check.GetTypeAtLocation(node.Type())) || fragments != nil && l.checkedWideEnumerationAlias(node)) {
			continue
		}
		if node.Kind == ast.KindInterfaceDeclaration && l.managedValueType(l.check.GetTypeAtLocation(node.Name())) {
			continue
		}
		if node.Kind == ast.KindTypeAliasDeclaration && node.Type().Kind == ast.KindTypeLiteral {
			l.recordAlias(l.check.GetSymbolAtLocation(node.Name()), node, node)
			continue
		}
		if node.Kind == ast.KindVariableStatement {
			declarations := node.AsVariableStatement().DeclarationList.AsVariableDeclarationList().Declarations.Nodes
			if len(declarations) == 1 {
				typ := declarations[0].Type()
				if fragments != nil && (l.contractType(typ, "OverloadFile") || l.contractType(typ, "OverloadLoad") || l.contractType(typ, "ScalarOverload") ||
					l.contractType(typ, "ProgramExport") || l.contractType(typ, "OpenOverloads")) {
					continue
				}
			}
		}
		file := l.overloadFiles[node]
		scope := "#scope_file"
		if ast.GetCombinedModifierFlags(node)&ast.ModifierFlagsExport != 0 {
			scope = "#scope_export"
		}
		if member, ok := l.scalarOverloads[node]; ok {
			scope = "#scope_" + member.scope
		}
		if file.scope != "" {
			scope = "#scope_" + file.scope
		}
		if l.closureValues {
			l.routeClosureDeclaration(node, scope)
			continue
		}
		l.overloadCaller = node
		beginFragment()
		l.line(node, scope)
		l.declaration(node)
		endFragment(node)
	}
	l.overloadCaller = nil
	if l.err != nil {
		return moduleOutput{}, l.err
	}
	if fragments != nil && !l.renderOverloadFiles(&output, declarationOrder, fragments) {
		return moduleOutput{}, l.err
	}
	if l.closureValues {
		l.emitClosureModuleInit()
		if l.closureEntryModule() {
			if l.closureMainName == "" {
				l.fail(file.AsNode(), "closure.entry_missing", "closure programs require a main procedure")
			} else {
				l.emitClosureMainWrapper(l.closureMainNode, l.closureMainName)
			}
		}
	}
	l.finishCore(file)
	if len(l.aliases) > 0 || l.optionalFields || l.scalarValues || l.managed != nil {
		var prefix strings.Builder
		lines := make([]sourceSpan, 0, 4+2*len(l.aliases)+len(output.Lines))
		if l.optionalFields {
			prefix.WriteString("#scope_module\n__ts_optional :: #import \"std/option\";\n")
			span := l.span(file.AsNode())
			lines = append(lines, span, span)
		}
		if l.scalarValues {
			prefix.WriteString("#scope_module\n__ts_values :: #import \"std/typescript_values\";\n")
			span := l.span(file.AsNode())
			lines = append(lines, span, span)
		}
		if l.managed != nil || l.closureValues || l.nativeCompletions {
			prefix.WriteString("#scope_module\n__ts_objects :: #import \"std/typescript_objects\";\n")
			span := l.span(file.AsNode())
			lines = append(lines, span, span)
		}
		if l.closureValues || l.plainContext || l.nativeCompletions {
			prefix.WriteString("#scope_module\n__ts_closures :: #import \"std/typescript_closures\";\n")
			span := l.span(file.AsNode())
			lines = append(lines, span, span)
		}
		if l.asyncValues {
			prefix.WriteString("#scope_module\n__ts_async :: #import \"std/typescript_async\";\n")
			span := l.span(file.AsNode())
			lines = append(lines, span, span)
		}
		if l.needsClassRealm() || l.nativeCompletions {
			prefix.WriteString("#scope_module\n__ts_classes :: #import \"std/typescript_classes\";\n")
			span := l.span(file.AsNode())
			lines = append(lines, span, span)
		}
		for _, alias := range l.aliases {
			if len(alias.lines) == 0 {
				continue
			}
			scope := "#scope_file"
			if alias.public {
				scope = "#scope_export"
			}
			prefix.WriteString(scope + "\n")
			lines = append(lines, alias.lines[0].span)
			for _, line := range alias.lines {
				l.writeLineTo(&prefix, &lines, line)
			}
		}
		for index := range output.imports {
			output.imports[index].generatedLine += len(lines)
		}
		if output.bootLine != 0 {
			output.bootLine += len(lines)
			output.bootByte += prefix.Len()
		}
		output.Lines = append(lines, output.Lines...)
		output.text = prefix.String() + l.text.String()
	} else {
		output.text = l.text.String()
	}
	return output, l.err
}

func (l *lowerer) span(node *ast.Node) sourceSpan {
	return l.rewrites.span(l.file, astnav.GetStartOfNode(node, l.file, false), node.End())
}

func (l *lowerer) fail(node *ast.Node, code, message string) string {
	if l.err == nil {
		l.err = frontendError{l.span(node), "ts2zi." + code, message}
	}
	return ""
}

func (l *lowerer) unsupported(node *ast.Node, category string) string {
	return l.fail(node, "lower."+category, "native lowering for "+node.KindString()+" is pending")
}

func (l *lowerer) line(node *ast.Node, text string) {
	if l.err != nil {
		return
	}
	l.flushClosurePending()
	line := emittedLine{l.span(node), text}
	if l.body != nil {
		*l.body = append(*l.body, line)
		return
	}
	l.writeLine(line)
}

func (l *lowerer) writeLine(line emittedLine) {
	text := &l.text
	if l.companionText != nil {
		text = l.companionText
	}
	l.writeLineTo(text, &l.output.Lines, line)
}

func (l *lowerer) writeLineTo(text *strings.Builder, lines *[]sourceSpan, line emittedLine) {
	*lines = append(*lines, line.span)
	for {
		open := strings.IndexByte(line.text, 0)
		if open < 0 {
			for index, chunk := range wrapLongLine(line.text) {
				if index > 0 {
					*lines = append(*lines, line.span)
				}
				text.WriteString(chunk)
				text.WriteByte('\n')
			}
			return
		}
		text.WriteString(line.text[:open])
		id, tail, _ := strings.Cut(line.text[open+1:], "\x00")
		index, _ := strconv.Atoi(id)
		text.WriteByte('\n')
		for _, inner := range l.bodies[index] {
			l.writeLineTo(text, lines, inner)
		}
		*lines = append(*lines, line.span)
		line.text = tail
	}
}

func (l *lowerer) synthetic(node *ast.Node) bool {
	r := l.rewrites[l.file.FileName()]
	return r != nil && r.synthetic(astnav.GetStartOfNode(node, l.file, false))
}

func (l *lowerer) lowerImport(node *ast.Node, nativeModules map[string]string) {
	decl := node.AsImportDeclaration()
	if decl.ModuleSpecifier.Text() == contractModule {
		l.lowerContractImport(node)
		return
	}
	if opened := l.overloadOpenViews[node]; opened != nil {
		if len(l.overloadLoads) == 0 || l.overloadFiles[opened].scope == "" {
			l.fail(node, "contract.overload_open", "an open import view requires an authored overload file import")
			return
		}
		for _, entry := range decl.ImportClause.AsImportClause().NamedBindings.Elements() {
			l.imports[l.check.GetSymbolAtLocation(entry.Name())] = l.name(entry.PropertyNameOrName())
		}
		return
	}
	resolved := l.program.GetResolvedModuleFromModuleSpecifier(l.file, decl.ModuleSpecifier)
	if !resolved.IsResolved() {
		l.fail(node, "module.unresolved", "tsgo could not resolve "+decl.ModuleSpecifier.Text())
		return
	}
	if len(l.output.imports) == 0 {
		l.line(node, "#scope_module")
	}
	var bindings *ast.Node
	if decl.ImportClause != nil {
		clause := decl.ImportClause.AsImportClause()
		if clause.Name() != nil {
			l.unsupported(clause.Name(), "default_import")
			return
		}
		bindings = clause.NamedBindings
	}
	serial := len(l.output.Lines)
	if l.companionText != nil {
		serial = l.overloadImportSerial
		l.overloadImportSerial++
	}
	alias := fmt.Sprintf("__ts_import_%d", serial)
	if bindings != nil && bindings.Kind == ast.KindNamespaceImport {
		alias = l.declaredName(bindings.Name())
	}
	open := l.overloadOpens[node]
	if file := l.overloadFiles[node]; file.scope != "" {
		open.scope = file.scope
	}
	prefix := alias + " :: "
	switch open.form {
	case "open":
		prefix = ""
	case "using":
		prefix = "using " + prefix
	}
	emitImport := func(target string, file bool) {
		if open.scope != "" && open.scope != "module" {
			l.line(node, "#scope_"+open.scope)
		}
		keyword := "#import "
		if file {
			keyword = "#import, file "
		}
		l.line(node, prefix+keyword+quoteZiran(target)+";")
	}
	spelling := decl.ModuleSpecifier.Text()
	relative := strings.HasPrefix(spelling, "./") || strings.HasPrefix(spelling, "../")
	if resolved.IsCustomResolution && !relative && !filepath.IsAbs(spelling) {
		emitImport(spelling, false)
	} else if native := nativeModules[resolved.ResolvedFileName.AsString()]; native != "" {
		if relative && resolved.IsCustomResolution {
			emitImport(spelling, true)
		} else {
			emitImport(native, false)
		}
	} else {
		if l.outputs[resolved.ResolvedFileName] == "" {
			l.fail(node, "module.native_contract", "no checked implementation for "+decl.ModuleSpecifier.Text())
			return
		}
		path, err := filepath.Rel(filepath.Dir(l.file.FileName().AsString()), resolved.ResolvedFileName.AsString())
		if err != nil {
			l.fail(node, "module.path", err.Error())
			return
		}
		emitImport(filepath.ToSlash(path), true)
	}
	if l.outputs[resolved.ResolvedFileName] != "" {
		l.noteModuleDependency(node, alias)
	}
	span := l.span(decl.ModuleSpecifier)
	l.output.imports = append(l.output.imports, importPosition{len(l.output.Lines), span.Line, span.Column})
	if open.scope != "" && open.scope != "module" {
		l.line(node, "#scope_module")
	}
	if bindings == nil {
		return
	}
	if bindings.Kind == ast.KindNamespaceImport {
		l.imports[l.check.GetSymbolAtLocation(bindings.Name())] = alias
		if l.core.plan.closures[resolved.ResolvedFileName] && l.closureValues {
			l.moduleLexicalCells = true
		}
		return
	}
	for _, entry := range bindings.Elements() {
		symbol := l.check.GetSymbolAtLocation(entry.Name())
		name := l.name(entry.PropertyNameOrName())
		l.imports[symbol] = alias + "." + name
		if decl := l.importedClosureBinding(entry); decl != nil {
			binding := importedBindingCell(alias, name, decl)
			l.capturedSymbols[symbol] = binding
			l.moduleLexicalCells = l.moduleLexicalCells || binding.moduleLexical
		}
	}
}

func (l *lowerer) name(node *ast.Node) string {
	if node.Kind != ast.KindIdentifier {
		return l.unsupported(node, "identifier")
	}
	name := node.Text()
	for _, ch := range name {
		if ch != '_' && (ch < '0' || ch > '9') && (ch < 'A' || ch > 'Z') && (ch < 'a' || ch > 'z') {
			return l.fail(node, "lower.identifier", "identifier requires a native name encoding: "+name)
		}
	}
	if strings.HasPrefix(name, "__ts_") || strings.HasPrefix(name, "__tsx_") {
		return l.fail(node, "lower.identifier", "name uses the generated identifier prefix: "+name)
	}
	return name
}

func (l *lowerer) reference(node *ast.Node) string {
	if node.Kind == ast.KindQualifiedName {
		n := node.AsQualifiedName()
		return l.reference(n.Left) + "." + l.name(n.Right)
	}
	symbol := l.check.GetSymbolAtLocation(node)
	if ref := l.imports[symbol]; ref != "" {
		return ref
	}
	if ref := l.bindings[symbol]; ref != "" {
		return ref
	}
	if ref := l.overloadNames[symbol]; ref != "" {
		return ref
	}
	return l.name(node)
}

func (l *lowerer) binding(node *ast.Node) string {
	name := l.declaredName(node)
	symbol := l.check.GetSymbolAtLocation(node)
	if symbol == nil {
		return l.unsupported(node, "binding_symbol")
	}
	if l.used[name] {
		name = fmt.Sprintf("__ts_%s_%d", name, len(l.bindings))
	}
	l.used[name] = true
	l.bindings[symbol] = name
	return name
}

func (l *lowerer) startLocalBindings() {
	l.used = make(map[string]bool)
	for _, imported := range l.imports {
		if !strings.Contains(imported, ".") {
			l.used[imported] = true
		}
	}
}

func (l *lowerer) declaredName(node *ast.Node) string {
	name := l.name(node)
	if projected := l.overloadNames[l.check.GetSymbolAtLocation(node)]; projected != "" {
		name = projected
	}
	if l.globals != "" {
		switch name {
		case "NativeCaptureSafe", "NativeCaptureBorrowed", "NativeOwnedStorage", "NativeRef", "NativePtr", "NativeNullableRef", "NativeNullableProcedure", "NativeInput", "NativeSlice", "NativeArray", "nativeInit", "nativeRef", "nativeDeref", "nativePtrDeref", "nativePtrSet", "nativeAt", "nativeSet", "nativeSlice", "nativeCallerLocation", "nativePrint":
			return l.fail(node, "native.reserved_binding", "this identifier is reserved for a native TypeScript intrinsic")
		}
	}
	return name
}

func (l *lowerer) isNative(node *ast.Node) bool {
	if l.globals == "" || node.Kind != ast.KindIdentifier {
		return false
	}
	symbol := l.check.GetSymbolAtLocation(node)
	if symbol == nil {
		return false
	}
	for _, declaration := range symbol.Declarations() {
		if ast.GetSourceFileOfNode(declaration).FileName().AsString() == l.globals {
			return true
		}
	}
	return false
}

func nativeScalar(name string) bool {
	switch name {
	case "s8", "s16", "s32", "s64", "u8", "u16", "u32", "u64", "isize", "usize", "float32", "float64":
		return true
	default:
		return false
	}
}

func (l *lowerer) javaScriptArray(t *checker.Type) bool {
	if l.nativeText || t == nil {
		return false
	}
	if t.Flags()&checker.TypeFlagsUnion != 0 {
		return slices.ContainsFunc(t.Types(), l.javaScriptArray)
	}
	return t.IsTupleType() || l.check.IsArrayType(t)
}

func (l *lowerer) arrayLowering(node *ast.Node) string {
	return l.fail(node, "lower.javascript_array", "JavaScript array lowering is pending. Use NativeSlice<T> for a borrowed native slice")
}

func (l *lowerer) nativeArray(node *ast.Node, args []*ast.Node) string {
	if len(args) != 2 {
		return l.fail(node, "native.array_extent", "NativeArray requires an element type and a bigint extent")
	}
	extent := l.check.GetTypeAtLocation(args[1])
	if !extent.IsBigIntLiteral() {
		return l.fail(args[1], "native.array_extent", "NativeArray extent must resolve to a single nonnegative bigint literal")
	}
	value := extent.AsLiteralType().Value().(jsnum.PseudoBigInt).String()
	if _, err := strconv.ParseUint(value, 10, 31); err != nil {
		return l.fail(args[1], "native.array_extent", "NativeArray extent must fit a nonnegative signed 32-bit integer")
	}
	return "[" + value + "]" + l.typeNode(args[0])
}

func (l *lowerer) nativeArrayType(typ *checker.Type) bool {
	if l.globals == "" || typ == nil {
		return false
	}
	length := l.check.GetPropertyOfType(typ, "length")
	if length != nil {
		for _, declaration := range length.Declarations() {
			if ast.GetSourceFileOfNode(declaration).FileName().AsString() != l.globals {
				continue
			}
			for parent := declaration.Parent; parent != nil; parent = parent.Parent {
				if parent.Kind == ast.KindTypeAliasDeclaration && parent.Name().Text() == "NativeArray" {
					return true
				}
			}
		}
	}
	return false
}

func (l *lowerer) nativeArrayLiteralElement(node *ast.Node, typ *checker.Type) *ast.Node {
	if !l.nativeArrayType(typ) {
		return nil
	}
	if element := l.nativeArrayElement(l.arrayLiteralAnnotation(node)); element != nil {
		return element
	}
	if alias := typ.Alias(); alias != nil {
		for _, decl := range alias.Symbol().Declarations() {
			if decl.Kind == ast.KindTypeAliasDeclaration && len(decl.TypeParameters()) == 0 {
				return l.nativeArrayElement(decl.Type())
			}
		}
	}
	return nil
}

func (l *lowerer) arrayLiteralAnnotation(node *ast.Node) *ast.Node {
	for parent := node.Parent; parent != nil; parent = node.Parent {
		switch parent.Kind {
		case ast.KindParenthesizedExpression, ast.KindConditionalExpression:
			node = parent
		case ast.KindVariableDeclaration, ast.KindParameter, ast.KindArrowFunction:
			return parent.Type()
		case ast.KindPropertyAssignment:
			if parent.Initializer() != node || parent.Parent == nil {
				return nil
			}
			record := l.check.GetContextualType(parent.Parent, 0)
			if record == nil || parent.Name().Kind != ast.KindIdentifier {
				return nil
			}
			property := l.check.GetPropertyOfType(record, parent.Name().Text())
			if property == nil {
				return nil
			}
			for _, decl := range property.Declarations() {
				if decl.Kind == ast.KindPropertySignature && decl.Type() != nil {
					return decl.Type()
				}
			}
			return nil
		case ast.KindReturnStatement:
			for scope := parent.Parent; scope != nil; scope = scope.Parent {
				if ast.IsFunctionLike(scope) {
					return scope.Type()
				}
			}
			return nil
		case ast.KindCallExpression:
			call := parent.AsCallExpression()
			if l.isNative(call.Expression) && call.Expression.Text() == "nativeInit" &&
				call.TypeArguments != nil && len(call.TypeArguments.Nodes) == 1 &&
				len(call.Arguments.Nodes) == 1 && call.Arguments.Nodes[0] == node {
				return call.TypeArguments.Nodes[0]
			}
			index := slices.Index(parent.Arguments(), node)
			if sig := l.check.GetResolvedSignature(parent); index >= 0 && sig != nil && sig.Declaration() != nil {
				params := sig.Declaration().Parameters()
				if index < len(params) {
					return params[index].Type()
				}
			}
			return nil
		default:
			return nil
		}
	}
	return nil
}

func (l *lowerer) nativeArrayElement(expr *ast.Node) *ast.Node {
	for expr != nil {
		switch expr.Kind {
		case ast.KindParenthesizedType:
			expr = expr.Type()
		case ast.KindTypeReference:
			name := expr.AsTypeReferenceNode().TypeName
			if name.Kind == ast.KindIdentifier && name.Text() == "NativeArray" && l.isNative(name) && len(expr.TypeArguments()) == 2 {
				element := expr.TypeArguments()[0]
				if ast.GetSourceFileOfNode(element) == l.file {
					return element
				}
				switch element.Kind {
				case ast.KindNumberKeyword, ast.KindBooleanKeyword, ast.KindStringKeyword:
					return element
				case ast.KindTypeReference:
					ref := element.AsTypeReferenceNode().TypeName
					if ref.Kind == ast.KindIdentifier && nativeScalar(ref.Text()) && l.isNative(ref) {
						return element
					}
				}
				return nil
			}
			decl := l.declarationForName(name)
			if decl == nil || decl.Kind != ast.KindTypeAliasDeclaration || len(decl.TypeParameters()) != 0 {
				return nil
			}
			expr = decl.Type()
		default:
			return nil
		}
	}
	return nil
}

func (l *lowerer) resolvedType(node *ast.Node, t *checker.Type) string {
	if l.closureArrayElements(t) != nil {
		return l.closureValueType()
	}
	if l.javaScriptArray(t) {
		return l.arrayLowering(node)
	}
	if l.nativeText && (scalarKinds(t)&(scalarNull|scalarUndefined) != 0) {
		return l.fail(node, "native.dynamic_type", l.check.TypeToString(t)+" requires a native optional field or parameter")
	}
	if l.valueTagged(t) {
		return l.scalarOperation("Value")
	}
	flags := t.Flags()
	switch {
	case l.globals != "" && flags&(checker.TypeFlagsAny|checker.TypeFlagsUnknown) != 0:
		return l.fail(node, "native.dynamic_type", l.check.TypeToString(t)+" has no native checked representation")
	case flags&checker.TypeFlagsEnumLike != 0:
		return l.fail(node, "lower.enum", "enum values require an explicit native type")
	case scalarKinds(t) == scalarNumber:
		return "float64"
	case l.globals != "" && flags&checker.TypeFlagsBigIntLike != 0:
		return l.fail(node, "native.integer_width", "specify the native integer type with its width and signedness")
	case flags&checker.TypeFlagsBooleanLike != 0:
		return "bool"
	case scalarKinds(t) == scalarString:
		return l.stringType()
	case flags&checker.TypeFlagsVoid != 0:
		return "void"
	default:
		return l.fail(node, "lower.type", "native lowering for resolved type "+l.check.TypeToString(t)+" is pending")
	}
}

func (l *lowerer) typeNode(node *ast.Node) string {
	typ := l.check.GetTypeAtLocation(node)
	if l.functionValueType(typ) || l.classValueType(typ) || l.promiseValueType(typ) {
		return l.closureValueType()
	}
	if l.closureValues && l.closureArrayElements(typ) != nil {
		return l.closureValueType()
	}
	if l.javaScriptArray(typ) {
		return l.arrayLowering(node)
	}
	if l.managedValueType(typ) {
		return l.scalarOperation("Value")
	}
	switch node.Kind {
	case ast.KindAnyKeyword, ast.KindUnknownKeyword, ast.KindUndefinedKeyword:
		return l.resolvedType(node, l.check.GetTypeAtLocation(node))
	case ast.KindLiteralType, ast.KindUnionType:
		return l.resolvedType(node, l.check.GetTypeAtLocation(node))
	case ast.KindNumberKeyword, ast.KindBigIntKeyword, ast.KindBooleanKeyword, ast.KindStringKeyword, ast.KindVoidKeyword:
		return l.resolvedType(node, l.check.GetTypeAtLocation(node))
	case ast.KindTypeReference:
		if taggedScalar(typ) {
			return l.resolvedType(node, typ)
		}
		ref := node.AsTypeReferenceNode()
		if name := l.roundTripIntegerTypeName(ref.TypeName); name != "" {
			return name
		}
		if name := l.contractName(ref.TypeName); name != "" {
			return l.fail(node, "contract.type", name+" requires its native declaration form")
		}
		symbol := l.check.GetSymbolAtLocation(ref.TypeName)
		if bound, generic := l.genericTypes[symbol]; l.genericInputs && generic && !bound {
			l.genericTypes[symbol] = true
			return "$" + l.name(ref.TypeName)
		}
		if symbol != nil && symbol.Flags()&ast.SymbolFlagsAlias != 0 {
			symbol = l.check.GetAliasedSymbol(symbol)
		}
		if decl := recordAliasDeclaration(symbol); decl != nil {
			if ast.GetSourceFileOfNode(decl) != l.file {
				ref := l.reference(ref.TypeName)
				if dot := strings.LastIndexByte(ref, '.'); dot >= 0 && l.projectRecords[decl] != "" {
					return ref[:dot+1] + l.projectRecords[decl]
				}
				return l.fail(node, "lower.imported_record_alias", "no checked native record declaration for this imported type alias")
			}
			return l.recordAlias(symbol, node, decl)
		}
		name := l.reference(ref.TypeName)
		args := node.TypeArguments()
		if name == "NativeArray" && l.isNative(ref.TypeName) {
			return l.nativeArray(node, args)
		}
		if len(args) == 0 {
			return name
		}
		if len(args) == 1 && l.isNative(ref.TypeName) {
			switch name {
			case "NativeRef", "NativePtr":
				return "*" + l.typeNode(args[0])
			case "NativeSlice":
				return "[]" + l.typeNode(args[0])
			case "NativeNullableRef":
				if !nullableReferenceAnnotation(node) {
					return l.fail(node, "native.nullable_reference", "NativeNullableRef is a parameter, result or local binding type")
				}
				return "*" + l.typeNode(args[0])
			case "NativeNullableProcedure":
				if len(l.check.GetSignaturesOfType(l.check.GetTypeAtLocation(args[0]), checker.SignatureKindCall)) == 0 {
					return l.fail(node, "native.nullable_procedure", "NativeNullableProcedure requires a procedure type")
				}
				return l.typeNode(args[0])
			case "NativeInput":
				if node.Parent == nil || node.Parent.Kind != ast.KindParameter || node.Parent.Type() != node {
					return l.fail(node, "native.input_parameter", "NativeInput is only a parameter type")
				}
				return l.typeNode(args[0])
			}
		}
		types := make([]string, len(args))
		for i, arg := range args {
			types[i] = l.typeNode(arg)
		}
		return name + "(" + strings.Join(types, ", ") + ")"
	case ast.KindTypePredicate:
		if node.AsTypePredicateNode().AssertsModifier == nil {
			return "bool"
		}
		return "void"
	case ast.KindParenthesizedType:
		return l.typeNode(node.Type())
	case ast.KindFunctionType:
		signature := l.procedureType(node)
		if index, ok := l.procedureAliases[signature]; ok {
			l.aliases[index].public = l.aliases[index].public || publicSignature(node)
			return fmt.Sprintf("__ts_signature_%d", index)
		}
		if l.procedureAliases == nil {
			l.procedureAliases = make(map[string]int)
		}
		l.procedureAliases[signature] = len(l.aliases)
		alias := fmt.Sprintf("__ts_signature_%d", len(l.aliases))
		l.aliases = append(l.aliases, emittedAlias{[]emittedLine{{l.span(node), alias + " :: " + signature + ";"}}, publicSignature(node)})
		return alias
	case ast.KindTypeLiteral:
		return l.recordType(node, publicSignature(node))
	case ast.KindArrayType:
		return "[]" + l.typeNode(node.AsArrayTypeNode().ElementType)
	case ast.KindTupleType:
		elems := node.AsTupleTypeNode().Elements.Nodes
		if len(elems) == 0 {
			return l.unsupported(node, "tuple_type")
		}
		typeName := l.typeNode(elems[0])
		first := l.check.GetTypeAtLocation(elems[0])
		for _, elem := range elems[1:] {
			typ := l.check.GetTypeAtLocation(elem)
			if l.typeNode(elem) != typeName || !l.check.IsTypeAssignableTo(typ, first) || !l.check.IsTypeAssignableTo(first, typ) {
				return l.unsupported(elem, "heterogeneous_tuple_type")
			}
		}
		return fmt.Sprintf("[%d]%s", len(elems), typeName)
	default:
		return l.unsupported(node, "type")
	}
}

func nullableReferenceAnnotation(node *ast.Node) bool {
	annotation := node
	for annotation.Parent != nil && annotation.Parent.Kind == ast.KindParenthesizedType {
		annotation = annotation.Parent
	}
	declaration := annotation.Parent
	if declaration == nil || declaration.Type() != annotation {
		return false
	}
	if declaration.Kind == ast.KindParameter || ast.IsFunctionLike(declaration) {
		return true
	}
	if declaration.Kind != ast.KindVariableDeclaration {
		return false
	}
	for scope := declaration.Parent; scope != nil; scope = scope.Parent {
		if ast.IsFunctionLike(scope) {
			return true
		}
		if scope.Kind == ast.KindSourceFile {
			return false
		}
	}
	return false
}

func publicSignature(node *ast.Node) bool {
	for child := node; child.Parent != nil; child = child.Parent {
		switch child.Parent.Kind {
		case ast.KindBlock:
			return false
		case ast.KindSourceFile:
			return ast.GetCombinedModifierFlags(child)&ast.ModifierFlagsExport != 0
		}
	}
	return false
}

func (l *lowerer) declaration(node *ast.Node) {
	if l.wideEnumeration(node) {
		return
	}
	if l.lowerContractDeclaration(node) {
		return
	}
	if l.coreDeclaration(node) {
		return
	}
	switch node.Kind {
	case ast.KindFunctionDeclaration:
		l.function(node)
	case ast.KindVariableStatement:
		l.variables(node, true)
	case ast.KindInterfaceDeclaration:
		l.record(node)
	case ast.KindEnumDeclaration:
		l.enumeration(node)
	case ast.KindTypeAliasDeclaration:
		typ := node.Type()
		if typ.Kind == ast.KindFunctionType {
			l.line(node, l.declaredName(node.Name())+" :: "+l.procedureType(typ)+";")
		} else {
			l.line(node, l.declaredName(node.Name())+" :: "+l.typeNode(typ)+";")
		}
	case ast.KindEmptyStatement:
	default:
		l.unsupported(node, "declaration")
	}
}

func (l *lowerer) enumeration(node *ast.Node) {
	if l.globals == "" || node.ModifierFlags()&ast.ModifierFlagsAmbient != 0 {
		l.unsupported(node, "enum_declaration")
		return
	}
	symbol := l.check.GetSymbolAtLocation(node.Name())
	if symbol == nil || len(symbol.Declarations()) != 1 || len(node.Members()) == 0 {
		l.fail(node, "native.enum_declaration", "native enums require one nonempty declaration")
		return
	}
	l.line(node, l.declaredName(node.Name())+" :: enum s32 {")
	for _, member := range node.Members() {
		name := member.Name()
		if name.Kind != ast.KindIdentifier && (name.Kind != ast.KindStringLiteral || !compileSymbol(name.Text())) {
			l.fail(name, "native.enum_member", "native enum member names must be identifiers")
			return
		}
		value, ok := l.check.GetConstantValue(member).(jsnum.Number)
		number := float64(value)
		if !ok || number != math.Trunc(number) || number < -1<<31 || number > 1<<31-1 {
			l.fail(member, "native.enum_value", "native enum members require a constant signed 32-bit integer")
			return
		}
		l.line(member, name.Text()+" :: "+strconv.FormatInt(int64(number), 10)+";")
	}
	l.line(node, "}")
}

func recordAliasDeclaration(symbol *ast.Symbol) *ast.Node {
	if symbol != nil && symbol.Flags()&ast.SymbolFlagsTypeAlias != 0 {
		for _, decl := range symbol.Declarations() {
			if decl.Kind == ast.KindTypeAliasDeclaration && decl.Type().Kind == ast.KindTypeLiteral &&
				!ast.GetSourceFileOfNode(decl).IsDeclarationFile {
				return decl
			}
		}
	}
	return nil
}

func (l *lowerer) recordAlias(symbol *ast.Symbol, use, decl *ast.Node) string {
	if len(decl.TypeParameters()) != 0 || l.activeRecords[symbol] {
		return l.fail(use, "lower.record_alias", "native structural record alias requires a finite, non-generic value type")
	}
	l.activeRecords[symbol] = true
	name := l.recordType(decl.Type(), publicSignature(use) || publicSignature(decl))
	delete(l.activeRecords, symbol)
	l.projectRecords[decl] = name
	return name
}

func (l *lowerer) recordType(node *ast.Node, public bool) string {
	members := node.AsTypeLiteralNode().Members.Nodes
	if len(members) == 0 {
		return l.fail(node, "lower.empty_record", "the empty TypeScript object type has no fixed native record layout")
	}
	fields := make([]emittedLine, 0, len(members))
	for _, member := range members {
		if !l.recordMember(member) {
			return l.unsupported(member, "record_member")
		}
		field := l.recordField(member)
		fields = append(fields, emittedLine{l.span(member), field})
	}
	slices.SortFunc(fields, func(a, b emittedLine) int { return strings.Compare(a.text, b.text) })
	var shape strings.Builder
	for _, field := range fields {
		shape.WriteString(field.text)
		shape.WriteByte('\n')
	}
	name := fmt.Sprintf("__ts_record_%x", sha256.Sum256([]byte(shape.String())))
	if index, ok := l.recordAliases[name]; ok {
		l.aliases[index].public = l.aliases[index].public || public
	} else {
		span := l.span(node)
		lines := append([]emittedLine{{span, name + " :: struct {"}}, fields...)
		lines = append(lines, emittedLine{span, "}"})
		l.recordAliases[name] = len(l.aliases)
		l.aliases = append(l.aliases, emittedAlias{lines, public})
	}
	return name
}

func (l *lowerer) recordField(member *ast.Node) string {
	fieldType := l.memberType(member)
	if member.QuestionToken() != nil {
		if !l.nativeText && member.Kind == ast.KindPropertySignature && scalarKinds(l.check.GetTypeAtLocation(member.Type())) != 0 {
			fieldType = l.scalarOperation("PropertySlot")
		} else {
			fieldType = l.optionType(fieldType)
		}
	}
	return l.name(member.Name()) + ": " + fieldType
}

func (l *lowerer) record(node *ast.Node) {
	decl := node.AsInterfaceDeclaration()
	if decl.HeritageClauses != nil && !l.zeroInitializedHeritage(decl.HeritageClauses.Nodes) {
		l.unsupported(node, "interface_heritage")
		return
	}
	if l.callableRecord(node) {
		return
	}
	generic := ""
	if decl.TypeParameters != nil {
		var parameters []string
		for _, parameter := range decl.TypeParameters.Nodes {
			typ := parameter.AsTypeParameterDeclaration()
			if typ.Constraint != nil || typ.DefaultType != nil {
				l.unsupported(parameter, "type_parameter")
				return
			}
			parameters = append(parameters, "$"+l.name(parameter.Name())+": Type")
		}
		generic = "(" + strings.Join(parameters, ", ") + ")"
	}
	l.line(node, l.declaredName(node.Name())+" :: struct"+generic+" {")
	for _, member := range decl.Members.Nodes {
		if !l.recordMember(member) {
			l.unsupported(member, "record_member")
			return
		}
		l.line(member, l.recordField(member))
	}
	l.line(node, "}")
}

func (l *lowerer) flushClosurePending() {
	if l.closureDefer || len(l.closurePending) == 0 {
		return
	}
	pending := l.closurePending
	l.closurePending = nil
	for _, line := range pending {
		if l.body != nil {
			*l.body = append(*l.body, line)
			continue
		}
		l.writeLine(line)
	}
}

func (l *lowerer) zeroInitializedHeritage(clauses []*ast.Node) bool {
	if len(clauses) != 1 || clauses[0].AsHeritageClause().Token != ast.KindExtendsKeyword {
		return false
	}
	types := clauses[0].AsHeritageClause().Types.Nodes
	if len(types) != 1 || len(types[0].TypeArguments()) != 0 {
		return false
	}
	var name *ast.Node
	switch types[0].Kind {
	case ast.KindTypeReference:
		name = types[0].AsTypeReferenceNode().TypeName
	case ast.KindExpressionWithTypeArguments:
		name = types[0].AsExpressionWithTypeArguments().Expression
	}
	return name != nil && name.Kind == ast.KindIdentifier && name.Text() == "NativeZeroInitialized" && l.isNative(name)
}

const wrapLineBytes = 3000

func wrapLongLine(text string) []string {
	if strings.ContainsRune(text, '\n') {
		return strings.Split(text, "\n")
	}
	if len(text) <= wrapLineBytes {
		return []string{text}
	}
	var chunks []string
	depth, start := 0, 0
	quoted, escaped := false, false
	for index := 0; index < len(text); index++ {
		switch character := text[index]; {
		case quoted && escaped:
			escaped = false
		case quoted && character == '\\':
			escaped = true
		case character == '"':
			quoted = !quoted
		case quoted:
		case character == '(' || character == '[' || character == '{':
			depth++
		case character == ')' || character == ']' || character == '}':
			depth--
		case character == ',' && depth > 0 && index-start >= wrapLineBytes/2:
			chunks = append(chunks, text[start:index+1])
			start = index + 1
			for start < len(text) && text[start] == ' ' {
				start++
			}
		}
	}
	return append(chunks, text[start:])
}

func (l *lowerer) wideEnumeration(node *ast.Node) bool {
	if l.globals == "" {
		return false
	}
	if node.Kind == ast.KindTypeAliasDeclaration {
		return l.wideEnumerationValue(node.Name().Text()) != nil && l.checkedWideEnumerationAlias(node)
	}
	if node.Kind != ast.KindVariableStatement {
		return false
	}
	list := node.AsVariableStatement().DeclarationList
	declarations := list.AsVariableDeclarationList().Declarations.Nodes
	if list.Flags&ast.NodeFlagsConst == 0 || len(declarations) != 1 || declarations[0].Name().Kind != ast.KindIdentifier {
		return false
	}
	members := wideEnumerationMembers(declarations[0])
	if members == nil || l.wideEnumerationAlias(declarations[0].Name().Text()) == nil {
		return false
	}
	l.line(node, l.declaredName(declarations[0].Name())+" :: enum s64 {")
	for _, member := range members {
		value := member.Initializer()
		negative := ""
		if value.Kind == ast.KindPrefixUnaryExpression {
			negative = "-"
			value = value.AsPrefixUnaryExpression().Operand
		}
		l.line(member, member.Name().Text()+" :: "+negative+jsnum.ParsePseudoBigInt(value.Text())+";")
	}
	l.line(node, "}")
	return true
}

func wideEnumerationMembers(decl *ast.Node) []*ast.Node {
	value := decl.Initializer()
	if decl.Type() != nil || value == nil || value.Kind != ast.KindAsExpression {
		return nil
	}
	cast := value.AsAsExpression()
	if !ast.IsConstTypeReference(cast.Type) || cast.Expression.Kind != ast.KindObjectLiteralExpression {
		return nil
	}
	members := cast.Expression.AsObjectLiteralExpression().Properties.Nodes
	if len(members) == 0 {
		return nil
	}
	for _, member := range members {
		if member.Kind != ast.KindPropertyAssignment || member.Name().Kind != ast.KindIdentifier {
			return nil
		}
		value := member.Initializer()
		if value.Kind == ast.KindPrefixUnaryExpression && value.AsPrefixUnaryExpression().Operator == ast.KindMinusToken {
			value = value.AsPrefixUnaryExpression().Operand
		}
		if value.Kind != ast.KindBigIntLiteral {
			return nil
		}
	}
	return members
}

func (l *lowerer) wideEnumerationValue(name string) *ast.Node {
	for _, statement := range l.file.Statements.Nodes {
		if statement.Kind != ast.KindVariableStatement {
			continue
		}
		for _, decl := range statement.AsVariableStatement().DeclarationList.AsVariableDeclarationList().Declarations.Nodes {
			if decl.Name().Kind == ast.KindIdentifier && decl.Name().Text() == name && wideEnumerationMembers(decl) != nil {
				return decl
			}
		}
	}
	return nil
}

func (l *lowerer) wideEnumerationAlias(name string) *ast.Node {
	for _, statement := range l.file.Statements.Nodes {
		if statement.Kind == ast.KindTypeAliasDeclaration && statement.Name().Text() == name && l.checkedWideEnumerationAlias(statement) {
			return statement
		}
	}
	return nil
}

func (l *lowerer) checkedWideEnumerationAlias(node *ast.Node) bool {
	typ := node.Type()
	if typ == nil || typ.Kind != ast.KindIndexedAccessType || len(node.TypeParameters()) != 0 {
		return false
	}
	access := typ.AsIndexedAccessTypeNode()
	object, index := access.ObjectType, access.IndexType
	for object.Kind == ast.KindParenthesizedType {
		object = object.Type()
	}
	if object.Kind != ast.KindTypeQuery || index.Kind != ast.KindTypeOperator {
		return false
	}
	keyed := index.AsTypeOperatorNode()
	if keyed.Operator != ast.KindKeyOfKeyword || keyed.Type.Kind != ast.KindTypeQuery {
		return false
	}
	value := l.wideEnumerationValue(node.Name().Text())
	if value == nil {
		return false
	}
	expected := l.check.GetSymbolAtLocation(value.Name())
	return expected != nil && l.check.GetSymbolAtLocation(object.AsTypeQueryNode().ExprName) == expected &&
		l.check.GetSymbolAtLocation(keyed.Type.AsTypeQueryNode().ExprName) == expected
}
