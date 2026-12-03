package main

import (
	"cmp"
	"context"
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"
	"slices"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/astnav"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
	"github.com/microsoft/TypeScript/tsc/internal/vfs"
)

type fixOptions struct {
	enabled bool
	write   bool
	root    string
}

type fixEdit struct {
	Span sourceSpan `json:"span"`
	Text string     `json:"text"`
}

type fixChange struct {
	Code  string     `json:"code"`
	Span  sourceSpan `json:"span"`
	Edits []fixEdit  `json:"edits"`
}

type fixNote struct {
	Code string     `json:"code"`
	Span sourceSpan `json:"span"`
	Text string     `json:"message"`
}

type fixReport struct {
	Applied bool           `json:"applied"`
	Before  map[string]int `json:"diagnostics_before"`
	After   map[string]int `json:"diagnostics_after"`
	Changes []fixChange    `json:"changes"`
	Notes   []fixNote      `json:"notes"`
}

type fixOverlay struct {
	vfs.FS
	files map[tspath.RootedFilePath]*sourceRewrite
}

func (fs fixOverlay) ReadFile(path tspath.RootedFilePath) (string, bool) {
	if file := fs.files[path]; file != nil {
		return file.text.String(), true
	}
	return fs.FS.ReadFile(path)
}

func fixProject(ctx context.Context, fs vfs.FS, config, root string, sources []string, globals string, imports nativeImportTable, nativeModules map[string]string, options fixOptions) error {
	if globals == "" {
		return frontendError{code: "ts2zi.fix.native_api", message: "fix mode requires checked native declarations"}
	}
	program, rewrites, err := prepareProject(ctx, fs, config, root, sources, globals, imports, nil, false)
	if err != nil {
		return err
	}
	editRoot := options.root
	if editRoot == "" {
		editRoot = root
		if config != "" {
			editRoot = filepath.Dir(config)
		}
	}
	editRoot, err = filepath.Abs(editRoot)
	if err != nil {
		return err
	}
	before := projectDiagnostics(ctx, program)
	report := fixReport{Before: fixCounts(before), Changes: []fixChange{}, Notes: []fixNote{}}
	ordered := slices.Clone(before)
	slices.SortStableFunc(ordered, ast.CompareDiagnostics)
	authored := make(map[string]*ast.SourceFile)
	seen := make(map[sourceSpan]bool)
	var changes []fixChange
	for _, diagnostic := range ordered {
		file := diagnostic.File()
		if file == nil {
			continue
		}
		span := rewrites.span(file, diagnostic.Pos(), diagnostic.End())
		if file.IsDeclarationFile {
			if diagnostic.Code() == 2315 && nativeModules[span.Path] != "" {
				report.Notes = append(report.Notes, fixNote{"ts2zi.fix.generated_type_reference", span, "repair the projected type at its source before editing authored files"})
			}
			continue
		}
		if diagnostic.Code() != 2540 && diagnostic.Code() != 2740 && diagnostic.Code() != 2739 && diagnostic.Code() != 2741 {
			continue
		}
		relative, err := filepath.Rel(editRoot, span.Path)
		if err != nil || !filepath.IsLocal(relative) {
			report.Notes = append(report.Notes, fixNote{"ts2zi.fix.outside_root", span, "source belongs to a dependency outside the project root"})
			continue
		}
		check, done := program.GetTypeCheckerForFile(ctx, file)
		planner := fixPlanner{file, check, rewrites[file.FileName()], globals, nativeModules}
		change, note := planner.plan(diagnostic, span)
		done()
		if note != nil {
			report.Notes = append(report.Notes, *note)
		}
		if change.Edits == nil || seen[change.Span] {
			continue
		}
		seen[change.Span] = true
		changes = append(changes, change)
		authored[span.Path] = planner.authoredFile()
	}
	for _, change := range changes {
		overlaps := false
		for _, prior := range report.Changes {
			if crossesFixSpan(prior, change) {
				overlaps = true
				break
			}
		}
		if overlaps {
			report.Notes = append(report.Notes, fixNote{"ts2zi.fix.overlap", change.Span, "another proposed edit overlaps this edit"})
			continue
		}
		report.Changes = append(report.Changes, change)
	}
	var files fixOverlay
	after := before
	verified := true
	for {
		files = assembleFixFiles(fs, authored, report.Changes)
		if len(files.files) == 0 {
			after = before
			break
		}
		checked, afterRewrites, err := prepareProject(ctx, files, config, root, sources, globals, imports, nil, false)
		if err != nil {
			return fmt.Errorf("ts2zi.fix.verify: %w", err)
		}
		after = projectDiagnostics(ctx, checked)
		unverified := newFixDiagnostics(before, rewrites, after, afterRewrites, files)
		if len(unverified) == 0 {
			break
		}
		report.Notes = append(report.Notes, unverified...)
		kept := discardUnverifiedFixes(report.Changes, unverified)
		if len(kept) == len(report.Changes) {
			verified = false
			break
		}
		report.Changes = kept
	}
	report.After = fixCounts(after)
	if options.write {
		if !verified {
			return frontendError{code: "ts2zi.fix.verify", message: "the edited project introduces diagnostics outside the proposed edits. Run --fix for their spans"}
		}
		if err := writeFixFiles(files); err != nil {
			return err
		}
		report.Applied = len(files.files) > 0
	}
	output := json.NewEncoder(os.Stdout)
	output.SetIndent("", "  ")
	return output.Encode(report)
}

type fixPlanner struct {
	file          *ast.SourceFile
	check         *checker.Checker
	rewrite       *sourceRewrite
	globals       string
	nativeModules map[string]string
}

func (p fixPlanner) authoredFile() *ast.SourceFile {
	if p.rewrite != nil {
		return p.rewrite.original
	}
	return p.file
}

func (p fixPlanner) plan(diagnostic *ast.Diagnostic, span sourceSpan) (fixChange, *fixNote) {
	node := astnav.GetTokenAtPosition(p.file, diagnostic.Pos())
	for node != nil {
		if diagnostic.Code() == 2540 && node.Kind == ast.KindBinaryExpression {
			if change := p.moduleAssignment(node); change.Edits != nil {
				return change, nil
			}
			break
		}
		if diagnostic.Code() != 2540 {
			if node.Kind == ast.KindObjectLiteralExpression {
				if change := p.recordLiteral(node, p.check.GetContextualType(node, 0)); change.Edits != nil {
					return change, nil
				}
				break
			}
			if node.Kind == ast.KindVariableDeclaration || node.Kind == ast.KindPropertyAssignment {
				if value := node.Initializer(); value != nil {
					target := p.check.GetContextualType(value, 0)
					if value.Kind == ast.KindObjectLiteralExpression {
						if change := p.recordLiteral(value, target); change.Edits != nil {
							return change, nil
						}
					}
					if diagnostic.Code() == 2740 && p.sliceArrayMismatch(value, target) {
						return fixChange{}, &fixNote{"ts2zi.fix.slice_array_type", span, "the declared array type requires owned array storage, but the value is a borrowed native slice"}
					}
				}
			}
		}
		if node.Kind == ast.KindBlock || node.Kind == ast.KindSourceFile {
			break
		}
		node = node.Parent
	}
	if diagnostic.Code() == 2540 {
		return fixChange{}, &fixNote{"ts2zi.fix.module_assignment", span, "cannot prove this is a simple assignment to a mutable native namespace export"}
	}
	return fixChange{}, &fixNote{"ts2zi.fix.native_record", span, "cannot identify a zero-initializable native record and its explicit type at this location"}
}

func (p fixPlanner) sliceArrayMismatch(value *ast.Node, expected *checker.Type) bool {
	if expected == nil || !p.check.IsArrayType(p.check.GetNonNullableType(expected)) {
		return false
	}
	symbol := p.check.GetTypeAtLocation(value).Symbol()
	if symbol != nil {
		for _, declaration := range symbol.Declarations() {
			if declaration.Kind == ast.KindInterfaceDeclaration && declaration.Name().Text() == "NativeSlice" &&
				ast.GetSourceFileOfNode(declaration).FileName().AsString() == p.globals {
				return true
			}
		}
	}
	return false
}

func (p fixPlanner) span(node *ast.Node) (sourceSpan, bool) {
	start := astnav.GetStartOfNode(node, p.file, false)
	end := node.End()
	if p.rewrite != nil {
		if p.rewrite.synthetic(start) || p.rewrite.synthetic(end-1) {
			return sourceSpan{}, false
		}
		start, end = p.rewrite.position(start, false), p.rewrite.position(end, true)
	}
	return spanAt(p.authoredFile(), start, end), true
}

func (p fixPlanner) global(name string, node *ast.Node, meaning ast.SymbolFlags) bool {
	symbol := p.check.ResolveName(name, node, meaning, false)
	if symbol != nil {
		for _, declaration := range symbol.Declarations() {
			if ast.GetSourceFileOfNode(declaration).FileName().AsString() == p.globals {
				return true
			}
		}
	}
	return false
}

func fixInsert(span sourceSpan, position int, text string, file *ast.SourceFile) fixEdit {
	if position == span.Start {
		span.End = span.Start
	} else {
		span = spanAt(file, position, position)
	}
	return fixEdit{span, text}
}

func (p fixPlanner) moduleAssignment(node *ast.Node) fixChange {
	binary := node.AsBinaryExpression()
	if binary.OperatorToken.Kind != ast.KindEqualsToken || node.Parent.Kind != ast.KindExpressionStatement ||
		binary.Left.Kind != ast.KindPropertyAccessExpression ||
		!p.global("nativeRef", node, ast.SymbolFlagsValue) || !p.global("nativeSet", node, ast.SymbolFlagsValue) {
		return fixChange{}
	}
	member := binary.Left.AsPropertyAccessExpression()
	if !p.moduleNamespace(member.Expression) {
		return fixChange{}
	}
	symbol := p.check.GetSymbolAtLocation(member.Name())
	if symbol != nil && symbol.Flags()&ast.SymbolFlagsAlias != 0 {
		symbol = p.check.GetAliasedSymbol(symbol)
	}
	if symbol == nil || len(symbol.Declarations()) != 1 {
		return fixChange{}
	}
	declaration := symbol.Declarations()[0]
	if declaration.Kind != ast.KindVariableDeclaration || declaration.Parent.Flags&ast.NodeFlagsLet == 0 ||
		p.nativeModules[ast.GetSourceFileOfNode(declaration).FileName().AsString()] == "" {
		return fixChange{}
	}
	span, ok := p.span(node)
	equals, atEquals := p.span(binary.OperatorToken)
	if !ok || !atEquals {
		return fixChange{}
	}
	file := p.authoredFile()
	edits := []fixEdit{
		fixInsert(span, span.Start, "nativeSet(nativeRef(", file),
		{equals, "),"},
	}
	target := p.check.GetTypeOfSymbol(symbol)
	if !p.check.IsTypeAssignableTo(p.check.GetTypeAtLocation(binary.Right), target) {
		if binary.Right.Kind != ast.KindObjectLiteralExpression {
			return fixChange{}
		}
		initialization := p.recordLiteral(binary.Right, target)
		if initialization.Edits == nil {
			return fixChange{}
		}
		edits = append(edits, initialization.Edits...)
	}
	edits = append(edits, fixInsert(span, span.End, ")", file))
	return fixChange{"ts2zi.fix.native_set", span, edits}
}

func (p fixPlanner) moduleNamespace(node *ast.Node) bool {
	symbol := p.check.GetSymbolAtLocation(node)
	if symbol == nil || symbol.Flags()&ast.SymbolFlagsAlias == 0 {
		return false
	}
	for _, decl := range symbol.Declarations() {
		switch decl.Kind {
		case ast.KindNamespaceImport:
			return true
		case ast.KindNamespaceExport:
			if node.Kind == ast.KindPropertyAccessExpression {
				return p.moduleNamespace(node.Expression())
			}
		}
	}
	return false
}

func (p fixPlanner) recordLiteral(node *ast.Node, typ *checker.Type) fixChange {
	if typ == nil || typ.Flags()&checker.TypeFlagsObject == 0 || !p.global("nativeInit", node, ast.SymbolFlagsValue) {
		return fixChange{}
	}
	marked := false
	for _, property := range p.check.GetPropertiesOfType(typ) {
		for _, declaration := range property.Declarations() {
			if declaration.Kind == ast.KindPropertySignature && declaration.Parent.Kind == ast.KindInterfaceDeclaration &&
				declaration.Parent.Name().Text() == "NativeZeroInitialized" &&
				ast.GetSourceFileOfNode(declaration).FileName().AsString() == p.globals {
				marked = true
				break
			}
		}
		if marked {
			break
		}
	}
	if !marked {
		return fixChange{}
	}
	for _, property := range node.AsObjectLiteralExpression().Properties.Nodes {
		if property.Kind != ast.KindPropertyAssignment ||
			property.Name().Kind == ast.KindComputedPropertyName {
			return fixChange{}
		}
	}
	name := p.recordTypeAt(node, typ)
	if name == "" || strings.ContainsAny(name, "{\n\r|") || strings.Contains(name, "import(") {
		return fixChange{}
	}
	span, ok := p.span(node)
	if !ok {
		return fixChange{}
	}
	file := p.authoredFile()
	return fixChange{"ts2zi.fix.native_init", span, []fixEdit{
		fixInsert(span, span.Start, "nativeInit<"+name+">(", file),
		fixInsert(span, span.End, ")", file),
	}}
}

func (p fixPlanner) recordTypeAt(node *ast.Node, typ *checker.Type) string {
	if node.Parent.Kind == ast.KindVariableDeclaration && node.Parent.Initializer() == node {
		if annotation := node.Parent.Type(); annotation != nil && p.check.GetTypeAtLocation(annotation) == typ {
			if span, ok := p.span(annotation); ok {
				return p.authoredFile().Text()[span.Start:span.End]
			}
		}
	}
	return p.check.TypeToStringEx(typ, node, checker.TypeFormatFlagsNoTruncation, nil)
}

func crossesFixSpan(left, right fixChange) bool {
	if left.Span.Path != right.Span.Path {
		return false
	}
	for _, a := range left.Edits {
		for _, b := range right.Edits {
			if a.Span.Start < b.Span.End && b.Span.Start < a.Span.End {
				return true
			}
		}
	}
	return false
}

func assembleFixFiles(fs vfs.FS, authored map[string]*ast.SourceFile, changes []fixChange) fixOverlay {
	type orderedEdit struct {
		fixEdit
		change sourceSpan
	}
	perFile := make(map[string][]orderedEdit)
	for _, change := range changes {
		for _, edit := range change.Edits {
			perFile[edit.Span.Path] = append(perFile[edit.Span.Path], orderedEdit{edit, change.Span})
		}
	}
	files := fixOverlay{FS: fs, files: make(map[tspath.RootedFilePath]*sourceRewrite)}
	for path, edits := range perFile {
		slices.SortStableFunc(edits, func(a, b orderedEdit) int {
			if order := cmp.Compare(a.Span.Start, b.Span.Start); order != 0 {
				return order
			}
			return cmp.Compare(b.change.Start, a.change.Start)
		})
		original := authored[path]
		rewrite := &sourceRewrite{original: original}
		at := 0
		for _, edit := range edits {
			rewrite.copy(at, edit.Span.Start)
			rewrite.write(edit.Text, edit.Span.Start, edit.Span.End, false)
			at = edit.Span.End
		}
		rewrite.copy(at, len(original.Text()))
		files.files[original.FileName()] = rewrite
	}
	return files
}

func discardUnverifiedFixes(changes []fixChange, diagnostics []fixNote) []fixChange {
	rejected := make(map[int]bool)
	for _, diagnostic := range diagnostics {
		best := -1
		for index, change := range changes {
			span := change.Span
			if diagnostic.Span.Path != span.Path || diagnostic.Span.Start < span.Start || diagnostic.Span.Start > span.End {
				continue
			}
			if best < 0 || span.End-span.Start < changes[best].Span.End-changes[best].Span.Start {
				best = index
			}
		}
		if best >= 0 {
			rejected[best] = true
		}
	}
	kept := make([]fixChange, 0, len(changes)-len(rejected))
	for index, change := range changes {
		if !rejected[index] {
			kept = append(kept, change)
		}
	}
	return kept
}

func fixCounts(diagnostics []*ast.Diagnostic) map[string]int {
	counts := make(map[string]int)
	for _, diagnostic := range diagnostics {
		counts[fmt.Sprintf("TS%d", diagnostic.Code())]++
	}
	return counts
}

func newFixDiagnostics(before []*ast.Diagnostic, beforeRewrites sourceRewrites, after []*ast.Diagnostic, afterRewrites sourceRewrites, files fixOverlay) []fixNote {
	type identity struct {
		path  string
		start int
		code  int32
	}
	key := func(diagnostic *ast.Diagnostic, rewrites sourceRewrites, edited bool) (sourceSpan, identity) {
		var span sourceSpan
		if file := diagnostic.File(); file != nil {
			span = rewrites.span(file, diagnostic.Pos(), diagnostic.End())
			if source := files.files[file.FileName()]; edited && source != nil {
				span = spanAt(source.original, source.position(span.Start, false), source.position(span.End, true))
			}
		}
		return span, identity{span.Path, span.Start, int32(diagnostic.Code())}
	}
	previous := make(map[identity]int)
	for _, diagnostic := range before {
		_, id := key(diagnostic, beforeRewrites, false)
		previous[id]++
	}
	var notes []fixNote
	ordered := slices.Clone(after)
	slices.SortStableFunc(ordered, ast.CompareDiagnostics)
	for _, diagnostic := range ordered {
		span, id := key(diagnostic, afterRewrites, true)
		if previous[id] > 0 {
			previous[id]--
			continue
		}
		notes = append(notes, fixNote{"ts2zi.fix.new_diagnostic", span, fmt.Sprintf("TS%d: %s", diagnostic.Code(), diagnostic.String())})
	}
	return notes
}

func writeFixFiles(files fixOverlay) error {
	paths := make([]string, 0, len(files.files))
	for path := range files.files {
		paths = append(paths, path.AsString())
	}
	slices.Sort(paths)
	for _, path := range paths {
		original := files.files[tspath.ToRootedFilePath(path, "")].original
		info, err := os.Lstat(path)
		if err != nil {
			return err
		}
		data, err := os.ReadFile(path)
		if err != nil {
			return err
		}
		if !info.Mode().IsRegular() || string(data) != original.Text() {
			return frontendError{code: "ts2zi.fix.source_changed", message: path}
		}
	}
	for _, path := range paths {
		rewrite := files.files[tspath.ToRootedFilePath(path, "")]
		if err := replaceFixFile(path, rewrite.text.String()); err != nil {
			return err
		}
	}
	return nil
}

func replaceFixFile(path, text string) error {
	info, err := os.Stat(path)
	if err != nil {
		return err
	}
	file, err := os.CreateTemp(filepath.Dir(path), ".ts2zi-fix-")
	if err != nil {
		return err
	}
	defer os.Remove(file.Name())
	defer file.Close()
	if err := file.Chmod(info.Mode().Perm()); err != nil {
		return err
	}
	if _, err := file.WriteString(text); err != nil {
		return err
	}
	if err := file.Close(); err != nil {
		return err
	}
	return os.Rename(file.Name(), path)
}
