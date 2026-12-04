package main

import (
	"context"
	"fmt"
	"slices"
	"strings"
	"sync"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/astnav"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
)

type exceptionProject struct {
	bridges          map[*ast.Node]bool
	throwing         map[*ast.Node]bool
	modules          map[tspath.RootedFilePath]int
	entries          map[*ast.Node]bool
	catches          map[*ast.Symbol]bool
	throws           []*ast.Node
	nativeTrapCaught map[*ast.Node]bool
	nativeDivisions  map[*ast.Node]bool
}

var exceptionRegistry struct {
	sync.Mutex
	projects map[*compiler.Program]*exceptionProject
}

func registerExceptions(program *compiler.Program, project *exceptionProject) {
	exceptionRegistry.Lock()
	defer exceptionRegistry.Unlock()
	if exceptionRegistry.projects == nil {
		exceptionRegistry.projects = make(map[*compiler.Program]*exceptionProject)
	}
	exceptionRegistry.projects[program] = project
}

func exceptionsFor(program *compiler.Program) *exceptionProject {
	exceptionRegistry.Lock()
	defer exceptionRegistry.Unlock()
	return exceptionRegistry.projects[program]
}

func releaseExceptions(program *compiler.Program) {
	exceptionRegistry.Lock()
	defer exceptionRegistry.Unlock()
	delete(exceptionRegistry.projects, program)
}

var externalCallDispatch func(*lowerer, *ast.Node) bool

// externalThrowingCall reports a prelude dispatch that lowers to a throwing
// authored procedure during exception analysis; it returns the callee
// declaration so caller edges propagate to the enclosing function.
var externalThrowingCall func(program *compiler.Program, check *checker.Checker, call *ast.Node) *ast.Node

// externalThrowingCallee is the lowering counterpart of externalThrowingCall:
// it reports a dispatched call that the statement planner must stage like an
// authored throwing call.
var externalThrowingCallee func(*lowerer, *ast.Node) *ast.Node

type pendingKind int

const (
	pendingThrow pendingKind = iota
	pendingReturn
	pendingBreak
	pendingContinue
)

var pendingNames = [...]string{"Throw", "Return", "Break", "Continue"}

type regionPhase int

const (
	phaseBody regionPhase = iota
	phaseCatch
	phaseFinally
)

type exceptionRegion struct {
	loops   int
	phase   regionPhase
	catches bool
	finally bool
	label   string
	pending string
	routed  [2][4]bool
}

type exceptionFunction struct {
	parent     *exceptionFunction
	throws     bool
	result     string
	slot       bool
	status     bool
	prologue   bool
	completion string
	exit       string
	slotValue  func(*ast.Node) string
	returns    []string
	regions    []*exceptionRegion
	tries      int
	values     int
	staged     map[*ast.Node]string
	current    *ast.Node
	lines      []emittedLine
	outer      *[]emittedLine
	roots      int
}

func analyzeExceptions(ctx context.Context, program *compiler.Program, files []*ast.SourceFile, paths map[tspath.RootedFilePath]string, entries []string, bridges map[*ast.Node]bool) *exceptionProject {
	project := &exceptionProject{bridges: bridges, throwing: make(map[*ast.Node]bool), modules: make(map[tspath.RootedFilePath]int, len(files)), catches: make(map[*ast.Symbol]bool), entries: make(map[*ast.Node]bool)}
	callers := make(map[*ast.Node][]*ast.Node)
	var work []*ast.Node
	hasNativeValues := slices.ContainsFunc(files, func(file *ast.SourceFile) bool {
		return slices.ContainsFunc(file.Statements.Nodes, roundTripDeclaration)
	})
	// Native procedure values keep a typed procedure ABI rather than the
	// managed closure dispatcher. Include every assignable authored target:
	// argument, return and aggregate flows can all deliver such a value to an
	// indirect call, even when its resolved declaration is only a signature.
	var nativeFunctions []*ast.Node
	nativeAddressed := make(map[*ast.Node]bool)
	if hasNativeValues {
		var collect func(*ast.Node) bool
		collect = func(node *ast.Node) bool {
			if ast.IsFunctionLike(node) && node.Body() != nil {
				nativeFunctions = append(nativeFunctions, node)
			}
			return node.ForEachChild(collect)
		}
		for _, file := range files {
			collect(file.AsNode())
			check, done := program.GetTypeCheckerForFile(ctx, file)
			var references func(*ast.Node) bool
			references = func(node *ast.Node) bool {
				if ast.IsFunctionLike(node) && node.Body() != nil && node.Kind != ast.KindFunctionDeclaration {
					nativeAddressed[node] = true
				}
				if node.Kind == ast.KindIdentifier {
					if symbol := check.GetSymbolAtLocation(node); symbol != nil {
						if symbol.Flags()&ast.SymbolFlagsAlias != 0 {
							symbol = check.GetAliasedSymbol(symbol)
						}
						if declaration := symbol.ValueDeclaration(); declaration != nil && declaration.Kind == ast.KindFunctionDeclaration && declaration.Body() != nil && node != declaration.Name() {
							value := node
							for value.Parent != nil && value.Parent.Kind == ast.KindParenthesizedExpression {
								value = value.Parent
							}
							if value.Parent == nil || value.Parent.Kind != ast.KindCallExpression || value.Parent.Expression() != value {
								nativeAddressed[declaration] = true
							}
						}
					}
				}
				return node.ForEachChild(references)
			}
			references(file.AsNode())
			done()
		}
	}
	type nativeUse struct {
		call, owner *ast.Node
		guarded     bool
	}
	nativeUses := make(map[*ast.Node][]nativeUse)
	nativeTraps := make(map[*ast.Node]bool)
	var nativeWork []*ast.Node
	type divisionUse struct {
		call, owner     *ast.Node
		caught, guarded bool
	}
	var divisions []divisionUse
	mark := func(owner *ast.Node) {
		if !project.throwing[owner] {
			project.throwing[owner] = true
			work = append(work, owner)
		}
	}
	for node := range bridges {
		mark(node)
	}
	for index, file := range files {
		project.modules[file.FileName()] = index + 1
		for _, entry := range entries {
			module, procedure, _ := strings.Cut(entry, ":")
			path := strings.TrimSuffix(paths[file.FileName()], ".zi")
			if path != module && !strings.HasSuffix(path, "/"+module) {
				continue
			}
			for _, statement := range file.Statements.Nodes {
				if statement.Kind == ast.KindFunctionDeclaration && statement.Name() != nil && statement.Name().Text() == procedure {
					project.entries[statement] = true
				}
			}
		}
		check, done := program.GetTypeCheckerForFile(ctx, file)
		integers := lowerer{file: file, check: check, program: program, roundTrip: slices.ContainsFunc(file.Statements.Nodes, roundTripDeclaration)}
		targets := func(typ *checker.Type) []*ast.Node {
			var result []*ast.Node
			for _, candidate := range nativeFunctions {
				if !nativeAddressed[candidate] {
					continue
				}
				value := candidate
				if candidate.Name() != nil {
					value = candidate.Name()
				}
				if check.IsTypeAssignableTo(check.GetTypeAtLocation(value), typ) {
					result = append(result, candidate)
				}
			}
			return result
		}
		var visit func(owner, node *ast.Node, caught bool)
		visit = func(owner, node *ast.Node, caught bool) {
			// A proved native shift traps on invalid counts; it is not a
			// recoverable TypeScript completion in the native-values contract.
			if integers.roundTripShiftDeclaration(node) {
				nativeTraps[node] = true
				nativeWork = append(nativeWork, node)
				return
			}
			if binary, _ := integers.roundTripDivision(node); binary != nil {
				use := divisionUse{call: node, caught: caught}
				for parent := node.Parent; parent != nil; parent = parent.Parent {
					if ast.IsFunctionLike(parent) {
						use.owner = parent
						break
					}
					use.guarded = use.guarded || parent.Kind == ast.KindTryStatement
				}
				divisions = append(divisions, use)
			}
			if integers.roundTrip && node.Kind == ast.KindFunctionType {
				// A callback signature and all its possible implementations must
				// agree about the completion parameter. A throwing implementation
				// therefore lifts the whole assignable family to that ABI.
				for _, candidate := range targets(check.GetTypeAtLocation(node)) {
					callers[candidate] = append(callers[candidate], node)
					callers[node] = append(callers[node], candidate)
				}
			}
			if hasNativeValues && node.Kind == ast.KindCallExpression {
				use := nativeUse{call: node}
				for parent := node.Parent; parent != nil; parent = parent.Parent {
					if ast.IsFunctionLike(parent) {
						use.owner = parent
						break
					}
					use.guarded = use.guarded || parent.Kind == ast.KindTryStatement
				}
				if signature := check.GetResolvedSignature(node); signature != nil {
					if callee := signature.Declaration(); callee != nil && ast.IsFunctionLike(callee) && callee.Body() != nil {
						nativeUses[callee] = append(nativeUses[callee], use)
					} else {
						for _, candidate := range targets(check.GetTypeAtLocation(node.Expression())) {
							nativeUses[candidate] = append(nativeUses[candidate], use)
						}
					}
				}
				for _, callee := range conditionalCallees(check, node) {
					nativeUses[callee] = append(nativeUses[callee], use)
				}
			}
			switch {
			case node.Kind == ast.KindFunctionDeclaration:
				owner, caught = node, false
			case ast.IsFunctionLike(node):
				owner, caught = nil, false
			case node.Kind == ast.KindThrowStatement:
				project.throws = append(project.throws, node)
				if owner != nil && !caught {
					mark(owner)
				}
			case node.Kind == ast.KindCallExpression && owner != nil && !caught:
				if callee := authoredProcedure(check, node); callee != nil {
					callers[callee] = append(callers[callee], owner)
				}
				if integers.roundTrip {
					if signature := check.GetResolvedSignature(node); signature != nil && signature.Declaration() != nil {
						callers[signature.Declaration()] = append(callers[signature.Declaration()], owner)
					}
				}
				for _, callee := range conditionalCallees(check, node) {
					callers[callee] = append(callers[callee], owner)
				}
				if externalThrowingCall != nil {
					if callee := externalThrowingCall(program, check, node); callee != nil {
						callers[callee] = append(callers[callee], owner)
					}
				}
			case node.Kind == ast.KindTryStatement:
				statement := node.AsTryStatement()
				absorbed := caught || endsAbruptly(statement.FinallyBlock)
				visit(owner, statement.TryBlock, absorbed || statement.CatchClause != nil)
				if statement.CatchClause != nil {
					visit(owner, statement.CatchClause, absorbed)
				}
				if statement.FinallyBlock != nil {
					visit(owner, statement.FinallyBlock, caught)
				}
				return
			}
			node.ForEachChild(func(child *ast.Node) bool {
				visit(owner, child, caught)
				return false
			})
		}
		visit(nil, file.AsNode(), false)
		done()
	}
	// A native operation remains a trap when no authored try can observe it.
	// Follow both direct and addressed callback edges from guarded calls so
	// their divisions instead participate in the ordinary completion ABI.
	edges := make(map[*ast.Node][]*ast.Node)
	guarded := make(map[*ast.Node]bool)
	var guardedWork []*ast.Node
	for callee, uses := range nativeUses {
		for _, use := range uses {
			if use.owner != nil {
				edges[use.owner] = append(edges[use.owner], callee)
			}
			if use.guarded && !guarded[callee] {
				guarded[callee] = true
				guardedWork = append(guardedWork, callee)
			}
		}
	}
	for len(guardedWork) > 0 {
		owner := guardedWork[len(guardedWork)-1]
		guardedWork = guardedWork[:len(guardedWork)-1]
		for _, callee := range edges[owner] {
			if !guarded[callee] {
				guarded[callee] = true
				guardedWork = append(guardedWork, callee)
			}
		}
	}
	for _, use := range divisions {
		if !use.guarded && !guarded[use.owner] {
			continue
		}
		if project.nativeDivisions == nil {
			project.nativeDivisions = make(map[*ast.Node]bool)
		}
		project.nativeDivisions[use.call] = true
		if use.owner != nil && !use.caught {
			mark(use.owner)
		}
	}
	for len(nativeWork) > 0 {
		callee := nativeWork[len(nativeWork)-1]
		nativeWork = nativeWork[:len(nativeWork)-1]
		for _, use := range nativeUses[callee] {
			if use.guarded {
				if project.nativeTrapCaught == nil {
					project.nativeTrapCaught = make(map[*ast.Node]bool)
				}
				project.nativeTrapCaught[use.call] = true
			}
			if use.owner != nil && !nativeTraps[use.owner] {
				nativeTraps[use.owner] = true
				nativeWork = append(nativeWork, use.owner)
			}
		}
	}
	for len(work) > 0 {
		callee := work[len(work)-1]
		work = work[:len(work)-1]
		for _, caller := range callers[callee] {
			mark(caller)
		}
	}
	return project
}

func completesNormally(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindReturnStatement, ast.KindThrowStatement, ast.KindBreakStatement, ast.KindContinueStatement:
		return false
	case ast.KindBlock:
		for _, statement := range node.Statements() {
			if !completesNormally(statement) {
				return false
			}
		}
	case ast.KindIfStatement:
		statement := node.AsIfStatement()
		return statement.ElseStatement == nil || completesNormally(statement.ThenStatement) || completesNormally(statement.ElseStatement)
	case ast.KindTryStatement:
		statement := node.AsTryStatement()
		if statement.FinallyBlock != nil && !completesNormally(statement.FinallyBlock) {
			return false
		}
		return completesNormally(statement.TryBlock) || statement.CatchClause != nil && completesNormally(statement.CatchClause.AsCatchClause().Block)
	}
	return true
}

func endsAbruptly(block *ast.Node) bool {
	return block != nil && !completesNormally(block)
}

func authoredProcedure(check *checker.Checker, call *ast.Node) *ast.Node {
	signature := check.GetResolvedSignature(call)
	if signature == nil {
		return nil
	}
	decl := signature.Declaration()
	if decl == nil || decl.Kind != ast.KindFunctionDeclaration || decl.Body() == nil || ast.GetSourceFileOfNode(decl).IsDeclarationFile {
		return nil
	}
	return decl
}

func conditionalCallees(check *checker.Checker, call *ast.Node) []*ast.Node {
	var callees []*ast.Node
	var leaves func(*ast.Node)
	leaves = func(node *ast.Node) {
		node = unwrapParens(node)
		switch node.Kind {
		case ast.KindConditionalExpression:
			choice := node.AsConditionalExpression()
			leaves(choice.WhenTrue)
			leaves(choice.WhenFalse)
		case ast.KindIdentifier:
			symbol := check.GetSymbolAtLocation(node)
			if symbol == nil {
				return
			}
			if symbol.Flags()&ast.SymbolFlagsAlias != 0 {
				symbol = check.GetAliasedSymbol(symbol)
			}
			decl := symbol.ValueDeclaration()
			if decl != nil && decl.Kind == ast.KindFunctionDeclaration && decl.Body() != nil && !ast.GetSourceFileOfNode(decl).IsDeclarationFile {
				callees = append(callees, decl)
			}
		}
	}
	if callee := unwrapParens(call.Expression()); callee.Kind == ast.KindConditionalExpression {
		leaves(callee)
	}
	return callees
}

func (l *lowerer) selectedThrowingCall(call *ast.Node) bool {
	for _, callee := range conditionalCallees(l.check, call) {
		if l.exceptions.throwing[callee] {
			return true
		}
	}
	return false
}

func (l *lowerer) bindingTagged(symbol *ast.Symbol) bool {
	return l.arrayNumberBinding(symbol) || l.valueTagged(l.declaredType(symbol)) || l.exceptions.catches[symbol]
}

func (l *lowerer) throwingCallee(call *ast.Node) *ast.Node {
	if externalThrowingCallee != nil {
		if callee := externalThrowingCallee(l, call); callee != nil {
			return callee
		}
	}
	if externalCallDispatch != nil && externalCallDispatch(l, call) {
		return nil
	}
	if callee := authoredProcedure(l.check, call); callee != nil && l.exceptions.throwing[callee] {
		return callee
	}
	if l.roundTrip {
		if signature := l.check.GetResolvedSignature(call); signature != nil && l.exceptions.throwing[signature.Declaration()] {
			return signature.Declaration()
		}
	}
	return nil
}

func (l *lowerer) adaptedEntry(node *ast.Node) bool {
	return l.exceptions.entries[node] && l.exceptions.throwing[node]
}

func (l *lowerer) procedureName(node *ast.Node, name string) string {
	if l.adaptedEntry(node) {
		return "__ts_throwing_" + name
	}
	return name
}

func signatureResult(signature string) (string, string) {
	depth, quoted, escaped := 0, false, false
	for index, ch := range signature {
		switch {
		case escaped:
			escaped = false
		case quoted && ch == '\\':
			escaped = true
		case ch == '"':
			quoted = !quoted
		case quoted:
		case ch == '(':
			depth++
		case ch == ')':
			depth--
			if depth == 0 {
				return signature[:index+1], strings.TrimPrefix(signature[index+1:], " -> ")
			}
		}
	}
	return signature, ""
}

func (l *lowerer) completionSignature(node *ast.Node, signature string) string {
	if !l.exceptions.throwing[node] {
		return signature
	}
	parameter := "__ts_output: *" + l.scalarOperation("Completion")
	if strings.HasPrefix(signature, "()") {
		return "(" + parameter + signature[1:]
	}
	return "(" + parameter + ", " + signature[1:]
}

func (l *lowerer) beginHandler(node *ast.Node, signature string) {
	_, result := signatureResult(signature)
	if l.adaptedEntry(node) && l.managedEntry(node) {
		l.fail(node, "lower.exceptions.managed_entry", "a managed program entry that may throw requires the merged host adapter")
	}
	throws := l.exceptions.throwing[node]
	l.handler = &exceptionFunction{
		throws:     throws,
		prologue:   throws,
		completion: "<<__ts_output",
		result:     result,
		staged:     make(map[*ast.Node]string),
		outer:      l.body,
		parent:     l.handler,
	}
	l.body = &l.handler.lines
}

func (l *lowerer) beginModuleHandler(node *ast.Node) {
	l.beginEntryHandler(node, "<<__ts_output", "return 1", "", nil, nil)
}

func (l *lowerer) beginEntryHandler(node *ast.Node, completion, exit, slot string, slotValue func(*ast.Node) string, returns []string) {
	l.handler = &exceptionFunction{
		throws:     true,
		completion: completion,
		exit:       exit,
		result:     slot,
		slotValue:  slotValue,
		returns:    returns,
		staged:     make(map[*ast.Node]string),
		outer:      l.body,
		parent:     l.handler,
	}
	l.body = &l.handler.lines
}

func (l *lowerer) endHandler(node *ast.Node) {
	h := l.handler
	l.handler, l.body = h.parent, h.outer
	if l.err != nil {
		return
	}
	var prologue []emittedLine
	span := l.span(node)
	if h.prologue {
		prologue = append(prologue, emittedLine{span, "<<__ts_output = " + l.scalarOperation("Completion") + ".{}"})
	}
	if h.status {
		prologue = append(prologue, emittedLine{span, "__ts_status: " + l.scalarOperation("Completion")})
	}
	if h.slot {
		prologue = append(prologue, emittedLine{span, "__ts_result: " + h.result})
	}
	if h.roots > 0 {
		prologue = append(prologue,
			emittedLine{span, "__ts_exception_context := __ts_closures.ModuleRealm()"},
			emittedLine{span, "if __ts_exception_context == null { __ts_closures.AbortUncaught(__ts_exception_context, null) }"},
			emittedLine{span, fmt.Sprintf("__ts_exception_frame := __ts_objects.OpenProcedureFrame(__ts_exception_context, %d)", h.roots)},
			emittedLine{span, "defer __ts_objects.CloseValueFrame(__ts_exception_context, __ts_exception_frame)"})
	}
	l.emitLines(append(prologue, h.lines...))
}

func (l *lowerer) emitLines(lines []emittedLine) {
	for _, line := range lines {
		if l.body != nil {
			*l.body = append(*l.body, line)
		} else {
			l.writeLine(line)
		}
	}
}

func (l *lowerer) capture(node *ast.Node) []emittedLine {
	var lines []emittedLine
	outer := l.body
	l.body = &lines
	l.blockContents(node)
	l.body = outer
	return lines
}

func (l *lowerer) section(node *ast.Node, label string, routed bool, lines []emittedLine) {
	if routed {
		l.line(node, "for "+label+": 0..0 {")
	} else {
		l.line(node, "{")
	}
	l.emitLines(lines)
	l.line(node, "}")
}

func anyKind(kinds [4]bool) bool {
	return kinds != [4]bool{}
}

func (l *lowerer) enterProcedureLiteral() *exceptionFunction {
	outer := l.handler
	l.handler = nil
	return outer
}

func (l *lowerer) leaveProcedureLiteral(outer *exceptionFunction) {
	l.handler = outer
}

func (l *lowerer) entryAdapter(node *ast.Node, name, signature string) {
	if !l.adaptedEntry(node) || l.err != nil {
		return
	}
	var arguments []string
	arguments = append(arguments, "*__ts_output")
	for _, parameter := range node.Parameters() {
		arguments = append(arguments, l.bindings[l.check.GetSymbolAtLocation(parameter.Name())])
	}
	_, result := signatureResult(signature)
	call := l.procedureName(node, name) + "(" + strings.Join(arguments, ", ") + ")"
	l.line(node, "#scope_module")
	l.line(node, "__ts_exceptions :: #import \"std/typescript_exceptions\";")
	l.line(node, "#scope_file")
	l.line(node, "__ts_site_text :: (site: "+l.scalarOperation("Site")+") -> string {")
	for _, thrown := range l.exceptions.throws {
		file := ast.GetSourceFileOfNode(thrown)
		span := l.rewrites.span(file, astnav.GetStartOfNode(thrown, file, false), thrown.End())
		l.line(node, fmt.Sprintf("if site.moduleIndex == %d && site.start == %d && site.end == %d { return %s }",
			l.exceptions.modules[file.FileName()], span.Start, span.End, quoteZiran(fmt.Sprintf("%s:%d:%d", span.Path, span.Line, span.Column))))
	}
	l.line(node, "return \"\"")
	l.line(node, "}")
	l.line(node, "#scope_export")
	l.line(node, name+" :: "+signature+" {")
	l.guardModuleEntry(node, "__ts_execution")
	l.line(node, "__ts_output: "+l.scalarOperation("Completion"))
	if result != "" {
		l.line(node, "__ts_result := "+call)
	} else {
		l.line(node, call)
	}
	l.line(node, "if __ts_output.kind == .Throw {")
	l.line(node, "__ts_exceptions.Uncaught(*__ts_output, __ts_site_text(__ts_output.site))")
	l.line(node, "}")
	if result != "" {
		l.line(node, "return __ts_result")
	}
	l.line(node, "}")
}

func (l *lowerer) site(node *ast.Node) string {
	span := l.span(node)
	return fmt.Sprintf("%s.{moduleIndex = %d, start = %d, end = %d}", l.scalarOperation("Site"), l.exceptions.modules[l.file.FileName()], span.Start, span.End)
}

func (l *lowerer) pending(kind pendingKind, value, site string, target int) string {
	fields := []string{"kind = ." + pendingNames[kind]}
	if value != "" {
		fields = append(fields, "value = "+value)
	}
	if site != "" {
		fields = append(fields, "site = "+site)
	}
	if kind == pendingBreak || kind == pendingContinue {
		fields = append(fields, fmt.Sprintf("target = %d", target))
	}
	return l.scalarOperation("PendingCompletion") + ".{" + strings.Join(fields, ", ") + "}"
}

func (l *lowerer) intercepting(kind pendingKind) *exceptionRegion {
	h := l.handler
	target := len(l.steps) - 1
	for index := len(h.regions) - 1; index >= 0; index-- {
		r := h.regions[index]
		switch kind {
		case pendingThrow:
			if (r.phase == phaseBody && (r.catches || r.finally)) || (r.phase == phaseCatch && r.finally) {
				return r
			}
		case pendingReturn:
			if r.phase != phaseFinally && r.finally {
				return r
			}
		default:
			if r.loops <= target {
				return nil
			}
			if r.phase != phaseFinally {
				return r
			}
		}
	}
	return nil
}

func (l *lowerer) route(source *ast.Node, kind pendingKind, value, site string) bool {
	r := l.intercepting(kind)
	if r == nil {
		return false
	}
	phase := 0
	if r.phase == phaseCatch {
		phase = 1
	}
	r.routed[phase][kind] = true
	if kind == pendingThrow && l.rootedCompletionFrame() {
		if l.nativeCompletions && !l.closureValues {
			slot := l.handler.roots
			l.handler.roots++
			value = fmt.Sprintf("__ts_objects.RootValue(__ts_exception_context, __ts_exception_frame, %d, %s)", slot, value)
		} else {
			value = l.closureFrameValue(source, value)
		}
	}
	l.line(source, r.pending+" = "+l.pending(kind, value, site, len(l.steps)-1))
	l.line(source, "break "+r.label)
	return true
}

func (l *lowerer) abruptReturn() string {
	if l.handler.result == "" {
		return "return"
	}
	l.handler.slot = true
	return "return __ts_result"
}

func (l *lowerer) routeThrow(source *ast.Node, value, site string) {
	if l.route(source, pendingThrow, value, site) {
		return
	}
	if !l.handler.throws {
		l.fail(source, "lower.exceptions.analysis", "exception analysis missed an uncaught throw in this procedure")
		return
	}
	l.line(source, l.handler.completion+" = "+l.scalarOperation("Completion")+".{kind = .Throw, value = "+value+", site = "+site+"}")
	if l.handler.exit != "" {
		l.line(source, l.handler.exit)
	} else {
		l.line(source, l.abruptReturn())
	}
}

func (l *lowerer) returnPending(source *ast.Node) {
	if l.handler.returns == nil {
		l.line(source, l.abruptReturn())
		return
	}
	l.handler.slot = true
	for _, text := range l.handler.returns {
		l.line(source, text)
	}
	if plan := l.activeClassConstructor(); plan != nil {
		l.finishClassConstructor(source, plan)
	}
	l.line(source, "return")
}

func (l *lowerer) completionGuard(source *ast.Node, value string) string {
	if l.handler == nil || l.err != nil {
		return ""
	}
	if l.intercepting(pendingThrow) == nil && (!l.handler.throws || l.handler.completion != "<<__ts_output") {
		return ""
	}
	var lines []emittedLine
	outer := l.body
	l.body = &lines
	l.routeThrow(source, value+".value", value+".site")
	l.body = outer
	texts := make([]string, 0, len(lines)+1)
	for _, line := range lines {
		if strings.HasPrefix(line.text, "break ") {
			texts = append(texts, value+".kind = .Normal")
		}
		texts = append(texts, line.text)
	}
	return "if " + value + ".kind == .Throw { " + strings.Join(texts, "; ") + " }"
}

func (l *lowerer) throwStatement(node *ast.Node) {
	if l.handler == nil {
		l.fail(node, "lower.exceptions.throw_context", "throw requires a procedure with an explicit completion output")
		return
	}
	value := node.Expression()
	if !l.scalarNeedsTag(value) && scalarKinds(l.check.GetTypeAtLocation(value)) == 0 {
		l.fail(value, "lower.exceptions.thrown_value", "thrown "+l.check.TypeToString(l.check.GetTypeAtLocation(value))+" has no checked value representation")
		return
	}
	if !l.rootedCompletionFrame() && !l.scalarCarrier(value) {
		l.fail(value, "lower.exceptions.managed_value", "a thrown value whose carrier may hold a managed reference requires rooted pending completions")
		return
	}
	text := l.scalarValue(value)
	if l.err != nil {
		return
	}
	l.routeThrow(node, text, l.site(node))
}

func (l *lowerer) scalarCarrier(node *ast.Node) bool {
	if l.managed == nil {
		return true
	}
	node = unwrapParens(node)
	if !l.scalarNeedsTag(node) || node.Kind == ast.KindNullKeyword {
		return true
	}
	if node.Kind != ast.KindIdentifier {
		return false
	}
	symbol := l.check.GetSymbolAtLocation(node)
	return l.exceptions.catches[symbol] || !l.managedValueType(l.declaredType(symbol))
}

func (l *lowerer) rootedCompletionFrame() bool {
	return l.closureValues && l.frame != nil || l.nativeCompletions && l.handler != nil
}

func (l *lowerer) routeReturn(node *ast.Node) bool {
	if l.handler == nil || l.intercepting(pendingReturn) == nil {
		return false
	}
	if l.async != nil {
		value := l.scalarOperation("Undefined") + "()"
		if expression := node.Expression(); expression != nil {
			value = l.closureArgumentValue(expression)
		}
		l.asyncReturn(node, value)
		return true
	}
	rootedResult := l.rootedCompletionFrame() && l.handler.slotValue != nil
	if !rootedResult && l.managedValueType(l.result) {
		l.fail(node, "lower.exceptions.managed_value", "returning a managed reference through finally requires a rooted result slot")
		return true
	}
	if value := node.Expression(); value != nil {
		l.handler.slot = true
		if l.handler.slotValue != nil {
			text := l.handler.slotValue(value)
			if rootedResult {
				text = l.closureFrameValue(value, text)
			}
			l.line(node, "__ts_result = "+text)
		} else {
			l.line(node, "__ts_result = "+l.valueFor(value, l.result))
		}
	} else if l.handler.slotValue != nil || scalarKinds(l.result)&scalarUndefined != 0 {
		l.handler.slot = true
		l.line(node, "__ts_result = "+l.scalarOperation("Undefined")+"()")
	}
	return l.route(node, pendingReturn, "", "")
}

func (l *lowerer) routeLoopExit(node *ast.Node) bool {
	if l.handler == nil {
		return false
	}
	if node.Label() != nil {
		for _, r := range l.handler.regions {
			if r.phase != phaseFinally {
				l.fail(node, "lower.exceptions.labeled_exit", "a labeled exit from a try region requires a labeled pending target")
				return true
			}
		}
		return false
	}
	kind := pendingBreak
	if node.Kind == ast.KindContinueStatement {
		kind = pendingContinue
	}
	return l.route(node, kind, "", "")
}

func (l *lowerer) exceptionTry(node *ast.Node) bool {
	if l.handler == nil {
		return false
	}
	statement := node.AsTryStatement()
	if l.async == nil && l.globals != "" && statement.CatchClause == nil && statement.FinallyBlock != nil &&
		!endsAbruptly(statement.FinallyBlock) && !l.mayThrow(statement.TryBlock) && !l.containsExit(statement.FinallyBlock) {
		return false
	}
	l.tryStatement(node)
	return true
}

func (l *lowerer) mayThrow(node *ast.Node) bool {
	found := false
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if found || ast.IsFunctionLike(child) {
			return found
		}
		if child.Kind == ast.KindThrowStatement || l.exceptions.nativeDivisions[child] || len(l.classes) != 0 && l.classOperation(child) ||
			child.Kind == ast.KindCallExpression && (l.throwingCallee(child) != nil || l.selectedThrowingCall(child)) {
			found = true
			return true
		}
		return child.ForEachChild(visit)
	}
	visit(node)
	return found
}

func (l *lowerer) containsExit(node *ast.Node) bool {
	found := false
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if found || ast.IsFunctionLike(child) {
			return found
		}
		switch child.Kind {
		case ast.KindReturnStatement, ast.KindThrowStatement, ast.KindBreakStatement, ast.KindContinueStatement:
			found = true
			return true
		}
		return child.ForEachChild(visit)
	}
	visit(node)
	return found
}

func (l *lowerer) tryStatement(node *ast.Node) {
	h := l.handler
	if h == nil {
		l.fail(node, "lower.exceptions.try_context", "try requires a procedure with an explicit completion output")
		return
	}
	statement := node.AsTryStatement()
	h.tries++
	id := h.tries
	r := &exceptionRegion{
		loops:   len(l.steps),
		catches: statement.CatchClause != nil,
		finally: statement.FinallyBlock != nil,
		label:   fmt.Sprintf("__ts_try_%d", id),
		pending: fmt.Sprintf("__ts_pending_%d", id),
	}
	l.line(node, "{")
	if l.async != nil && l.async.pending[node] != "" {
		r.pending = l.async.pending[node]
		l.line(node, "if !__ts_resuming {")
		l.line(node, r.pending+" = "+l.scalarOperation("PendingCompletion")+".{}")
		l.line(node, "}")
	} else {
		l.line(node, r.pending+": "+l.scalarOperation("PendingCompletion"))
	}
	h.regions = append(h.regions, r)
	body := l.capture(statement.TryBlock)
	l.section(statement.TryBlock, r.label, anyKind(r.routed[0]), body)
	normal := completesNormally(statement.TryBlock)
	if clause := statement.CatchClause; clause != nil {
		catch := clause.AsCatchClause()
		r.phase = phaseCatch
		r.label = fmt.Sprintf("__ts_catch_%d", id)
		thrown := r.routed[0][pendingThrow]
		exclusive := !normal && r.routed[0] == [4]bool{pendingThrow: true}
		if !exclusive || l.async != nil {
			l.line(clause, "if "+l.asyncCatchEntry(clause, r.pending+".kind == .Throw")+" {")
		} else {
			l.line(clause, "{")
		}
		if decl := catch.VariableDeclaration; decl != nil {
			if decl.Name().Kind != ast.KindIdentifier || decl.Initializer() != nil {
				l.unsupported(decl, "catch_binding")
				return
			}
			l.exceptions.catches[l.check.GetSymbolAtLocation(decl.Name())] = true
			if !l.asyncCatchBinding(decl, r.pending+".value") {
				l.line(decl, l.binding(decl.Name())+": "+l.scalarOperation("Value")+" = "+r.pending+".value")
			}
		}
		l.line(clause, r.pending+" = "+l.scalarOperation("PendingCompletion")+".{}")
		if h.completion != "<<__ts_output" {
			l.line(clause, h.completion+" = "+l.scalarOperation("Completion")+".{}")
		}
		lines := l.capture(catch.Block)
		l.section(clause, r.label, anyKind(r.routed[1]), lines)
		l.line(clause, "}")
		normal = normal || thrown && completesNormally(catch.Block)
	}
	r.phase = phaseFinally
	if statement.FinallyBlock != nil {
		l.line(statement.FinallyBlock, "{")
		l.blockContents(statement.FinallyBlock)
		l.line(statement.FinallyBlock, "}")
	}
	h.regions = h.regions[:len(h.regions)-1]
	routed := r.routed[1]
	for kind, used := range r.routed[0] {
		if used && (kind != int(pendingThrow) || !r.catches) {
			routed[kind] = true
		}
	}
	if endsAbruptly(statement.FinallyBlock) {
		routed = [4]bool{}
	}
	last := -1
	for kind, used := range routed {
		if used {
			last = kind
		}
	}
	for kind, used := range routed {
		if !used {
			continue
		}
		if kind == last && !normal {
			l.line(node, "{")
		} else {
			l.line(node, "if "+r.pending+".kind == ."+pendingNames[kind]+" {")
		}
		switch pendingKind(kind) {
		case pendingThrow:
			l.routeThrow(node, r.pending+".value", r.pending+".site")
		case pendingReturn:
			if l.async != nil {
				l.asyncReturn(node, r.pending+".value")
			} else if !l.route(node, pendingReturn, "", "") {
				l.returnPending(node)
			}
		case pendingBreak:
			if !l.route(node, pendingBreak, "", "") {
				l.line(node, "break")
			}
		case pendingContinue:
			if !l.route(node, pendingContinue, "", "") {
				l.emitLoopStep(l.steps[len(l.steps)-1], node)
				l.line(node, "continue")
			}
		}
		l.line(node, "}")
	}
	l.line(node, "}")
}

func (l *lowerer) stagedValue(node *ast.Node) (string, bool) {
	if l.handler == nil {
		return "", false
	}
	text, ok := l.handler.staged[node]
	return text, ok
}

func (l *lowerer) throwingCall(node *ast.Node, callee string, args []string) (string, bool) {
	if l.throwingCallee(node) == nil {
		return "", false
	}
	if l.handler == nil || l.handler.current != node {
		return l.fail(node, "lower.exceptions.call_position", "a call that may throw requires a statement-level evaluation point"), true
	}
	l.handler.status = true
	signature := l.check.GetResolvedSignature(node)
	if decl := signature.Declaration(); ast.GetSourceFileOfNode(decl) != l.file && l.adaptedEntry(decl) {
		dot := strings.LastIndexByte(callee, '.')
		callee = callee[:dot+1] + "__ts_throwing_" + callee[dot+1:]
	} else if l.adaptedEntry(decl) {
		callee = "__ts_throwing_" + callee
	}
	return callee + "(" + strings.Join(append([]string{"*__ts_status"}, args...), ", ") + ")", true
}

func (l *lowerer) stageStatement(node *ast.Node) bool {
	var roots []*ast.Node
	switch node.Kind {
	case ast.KindExpressionStatement, ast.KindReturnStatement, ast.KindThrowStatement:
		if node.Expression() != nil {
			roots = append(roots, node.Expression())
		}
	case ast.KindIfStatement:
		roots = append(roots, node.Expression())
	case ast.KindVariableStatement:
		for index, decl := range node.AsVariableStatement().DeclarationList.AsVariableDeclarationList().Declarations.Nodes {
			if decl.Initializer() == nil {
				continue
			}
			if index > 0 && l.containsThrowingCall(decl.Initializer()) {
				l.fail(decl, "lower.exceptions.call_position", "declare a binding whose initializer may throw in its own statement")
				return true
			}
			roots = append(roots, decl.Initializer())
		}
	case ast.KindWhileStatement, ast.KindDoStatement, ast.KindForStatement, ast.KindForOfStatement, ast.KindForInStatement:
		var header []*ast.Node
		switch node.Kind {
		case ast.KindForStatement:
			s := node.AsForStatement()
			header = []*ast.Node{s.Initializer, s.Condition, s.Incrementor}
		case ast.KindForOfStatement, ast.KindForInStatement:
			s := node.AsForInOrOfStatement()
			header = []*ast.Node{s.Initializer, s.Expression}
		default:
			header = []*ast.Node{node.Expression()}
		}
		for _, part := range header {
			if part != nil && l.containsThrowingCall(part) {
				l.fail(part, "lower.exceptions.call_position", "a loop header call that may throw requires a statement-level evaluation point")
				return true
			}
		}
	}
	if len(roots) == 0 {
		return false
	}
	for _, root := range roots {
		if !l.containsThrowingCall(root) {
			continue
		}
		if l.handler == nil {
			l.fail(root, "lower.exceptions.call_context", "a call that may throw requires a procedure with an explicit completion output")
			return true
		}
		if node.Kind == ast.KindExpressionStatement {
			expression := root
			for expression.Kind == ast.KindParenthesizedExpression {
				expression = expression.Expression()
			}
			if expression.Kind == ast.KindCallExpression && l.throwingCallee(expression) != nil {
				l.stageCall(expression, true)
				return true
			}
		}
		l.stageExpression(root)
	}
	return l.err != nil
}

func (l *lowerer) containsThrowingCall(node *ast.Node) bool {
	found := false
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if found || ast.IsFunctionLike(child) || l.asyncPlannedValue(child) != "" {
			return found
		}
		if child.Kind == ast.KindCallExpression && (l.exceptions.nativeDivisions[child] || l.throwingCallee(child) != nil || l.selectedThrowingCall(child)) {
			found = true
			return true
		}
		return child.ForEachChild(visit)
	}
	visit(node)
	return found
}

func (l *lowerer) stableIdentifier(node *ast.Node) bool {
	symbol := l.check.GetSymbolAtLocation(node)
	if symbol == nil || symbol.Flags()&ast.SymbolFlagsVariable == 0 || symbol.ValueDeclaration() == nil {
		return true
	}
	decl := symbol.ValueDeclaration()
	if decl.Kind == ast.KindParameter || ast.IsVarConst(decl) {
		return true
	}
	return ast.GetContainingFunction(decl) != nil
}

func (l *lowerer) stageExpression(root *ast.Node) {
	unstable := false
	var walk func(*ast.Node) bool
	walk = func(node *ast.Node) bool {
		if l.err != nil {
			return true
		}
		switch {
		case ast.IsFunctionLike(node) || l.asyncPlannedValue(node) != "":
			return false
		case l.exceptions.nativeDivisions[node]:
			if unstable {
				l.fail(node, "lower.exceptions.call_order", "an operand evaluated before this division that may throw requires a statement-level evaluation point")
				return true
			}
			l.stageDivision(node)
			return false
		case node.Kind == ast.KindCallExpression && l.selectedThrowingCall(node):
			l.fail(node, "lower.exceptions.branch_call", "a conditionally selected callee that may throw requires a statement-capable expression plan")
			return true
		case node.Flags&ast.NodeFlagsOptionalChain != 0 && !l.eagerChainCall(node):
			l.optionalChainOperands(node, walk)
			return false
		case node.Kind == ast.KindCallExpression && l.throwingCallee(node) != nil:
			outer := unstable
			node.ForEachChild(walk)
			if outer {
				l.fail(node, "lower.exceptions.call_order", "an operand evaluated before this call that may throw requires a statement-level evaluation point")
				return true
			}
			l.stageCall(node, false)
			unstable = false
			return false
		case node.Kind == ast.KindCallExpression:
			node.ForEachChild(walk)
			unstable = true
			return false
		case node.Kind == ast.KindConditionalExpression:
			conditional := node.AsConditionalExpression()
			walk(conditional.Condition)
			l.branchOperand(conditional.WhenTrue, walk)
			l.branchOperand(conditional.WhenFalse, walk)
			return false
		case node.Kind == ast.KindBinaryExpression:
			binary := node.AsBinaryExpression()
			switch binary.OperatorToken.Kind {
			case ast.KindAmpersandAmpersandToken, ast.KindBarBarToken, ast.KindQuestionQuestionToken:
				walk(binary.Left)
				l.branchOperand(binary.Right, walk)
				return false
			}
			if ast.IsAssignmentOperator(binary.OperatorToken.Kind) {
				node.ForEachChild(walk)
				unstable = true
				return false
			}
		case node.Kind == ast.KindPrefixUnaryExpression || node.Kind == ast.KindPostfixUnaryExpression:
			node.ForEachChild(walk)
			var operator ast.Kind
			if node.Kind == ast.KindPrefixUnaryExpression {
				operator = node.AsPrefixUnaryExpression().Operator
			} else {
				operator = node.AsPostfixUnaryExpression().Operator
			}
			if operator == ast.KindPlusPlusToken || operator == ast.KindMinusMinusToken {
				unstable = true
			}
			return false
		case node.Kind == ast.KindIdentifier:
			if !l.stableIdentifier(node) {
				unstable = true
			}
			return false
		}
		node.ForEachChild(walk)
		return false
	}
	walk(root)
}

func (l *lowerer) eagerChainCall(node *ast.Node) bool {
	return node.Kind == ast.KindCallExpression && l.knownOptionalCall(node) &&
		unwrapParens(node.Expression()).Flags&ast.NodeFlagsOptionalChain == 0
}

func (l *lowerer) optionalChainOperands(node *ast.Node, walk func(*ast.Node) bool) {
	switch node.Kind {
	case ast.KindCallExpression:
		if l.throwingCallee(node) != nil {
			l.fail(node, "lower.exceptions.branch_call", "a call that may throw inside an optional chain requires a statement-capable expression plan")
			return
		}
		walk(node.Expression())
		for _, argument := range node.Arguments() {
			l.branchOperand(argument, walk)
		}
	case ast.KindElementAccessExpression:
		walk(node.Expression())
		l.branchOperand(node.AsElementAccessExpression().ArgumentExpression, walk)
	default:
		node.ForEachChild(walk)
	}
}

func (l *lowerer) branchOperand(node *ast.Node, walk func(*ast.Node) bool) {
	if l.containsThrowingCall(node) {
		l.fail(node, "lower.exceptions.branch_call", "a conditionally evaluated call that may throw requires a statement-capable expression plan")
		return
	}
	walk(node)
}

func (l *lowerer) stageCall(node *ast.Node, statement bool) {
	h := l.handler
	if l.managedValueType(l.check.GetReturnTypeOfSignature(l.check.GetResolvedSignature(node))) {
		l.fail(node, "lower.exceptions.managed_value", "a managed reference returned by a call that may throw requires a rooted staging slot")
		return
	}
	h.current = node
	text := l.call(node, false)
	h.current = nil
	if l.err != nil {
		return
	}
	void := l.check.GetTypeAtLocation(node).Flags()&checker.TypeFlagsVoid != 0
	switch {
	case statement && void:
		l.line(node, text)
	case statement:
		l.line(node, "unused "+text)
	case void:
		l.fail(node, "lower.exceptions.void_value", "the result of a void call has no value")
		return
	default:
		h.values++
		value := fmt.Sprintf("__ts_value_%d", h.values)
		l.line(node, value+" := "+text)
		h.staged[node] = value
	}
	l.line(node, "if __ts_status.kind == .Throw {")
	l.routeThrow(node, "__ts_status.value", "__ts_status.site")
	l.line(node, "}")
}
