package main

import (
	"context"
	"fmt"
	"slices"
	"strconv"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/stringutil"
)

func usesNativeText(ctx context.Context, program *compiler.Program, files []*ast.SourceFile, globals string, nativeModules map[string]string) bool {
	if len(files) > 0 && !slices.ContainsFunc(files, func(file *ast.SourceFile) bool {
		return !slices.ContainsFunc(file.Statements.Nodes, roundTripDeclaration)
	}) {
		return true
	}
	if globals == "" {
		return false
	}
	for _, file := range files {
		if fileUsesNativeText(ctx, program, file, globals, nativeModules) {
			return true
		}
	}
	return false
}

func roundTripDeclaration(node *ast.Node) bool {
	if node.Kind != ast.KindTypeAliasDeclaration || node.Name().Text() != "ZiranRoundTrip" ||
		node.ModifierFlags()&ast.ModifierFlagsExport == 0 || len(node.TypeParameters()) != 0 {
		return false
	}
	typ := node.Type()
	if typ.Kind != ast.KindLiteralType {
		return false
	}
	literal := typ.AsLiteralTypeNode().Literal
	return literal.Kind == ast.KindStringLiteral && literal.Text() == "native-values"
}

func fileUsesNativeText(ctx context.Context, program *compiler.Program, file *ast.SourceFile, globals string, nativeModules map[string]string) bool {
	check, done := program.GetTypeCheckerForFile(ctx, file)
	defer done()
	var visit func(*ast.Node) bool
	visit = func(node *ast.Node) bool {
		switch node.Kind {
		case ast.KindImportDeclaration:
			path := node.AsImportDeclaration().ModuleSpecifier
			if path.Text() == contractModule {
				return true
			}
			resolution := program.GetResolvedModuleFromModuleSpecifier(file, path)
			if nativeModules[resolution.ResolvedFileName.AsString()] != "" {
				return true
			}
		case ast.KindIdentifier, ast.KindStringLiteral:
			symbol := check.GetSymbolAtLocation(node)
			if symbol == nil {
				break
			}
			declarations := symbol.Declarations()
			for _, declaration := range declarations {
				source := ast.GetSourceFileOfNode(declaration)
				if source == nil || source.FileName().AsString() != globals {
					continue
				}
				if declaration.Kind == ast.KindInterfaceDeclaration && slices.ContainsFunc(declarations, func(candidate *ast.Node) bool {
					file := ast.GetSourceFileOfNode(candidate)
					return candidate.Kind == ast.KindInterfaceDeclaration && file != nil && program.IsSourceFileDefaultLibrary(file.PathKey())
				}) {
					continue
				}
				return true
			}
		}
		return node.ForEachChild(visit)
	}
	return visit(file.AsNode())
}

func (l *lowerer) stringType() string {
	if l.nativeText {
		return "string"
	}
	return "*" + l.scalarOperation("StringData")
}

func (l *lowerer) stringLiteral(node *ast.Node) string {
	return l.internString(node.Text(), l.span(node))
}

func (l *lowerer) internString(text string, span sourceSpan) string {
	if name := l.stringLiterals[text]; name != "" {
		return "*" + name
	}
	if l.stringLiterals == nil {
		l.stringLiterals = make(map[string]string)
	}
	name := fmt.Sprintf("__ts_string_%d", len(l.stringLiterals))
	l.stringLiterals[text] = name
	typ := l.scalarOperation("StringData")
	var units []string
	eachUTF16Unit(text, func(unit uint16) {
		units = append(units, strconv.Itoa(int(unit)))
	})
	var lines []emittedLine
	fields := "length = 0"
	if len(units) != 0 {
		backing := name + "_units"
		box := fmt.Sprintf("%s: [%d]u16 = u16.[%s];", backing, len(units), strings.Join(units, ", "))
		lines = append(lines, emittedLine{span, box})
		fields = fmt.Sprintf("units = *%s[0], length = %d", backing, len(units))
	}
	lines = append(lines, emittedLine{span, name + ": " + typ + " = .{" + fields + "};"})
	l.aliases = append(l.aliases, emittedAlias{lines: lines})
	return "*" + name
}

func eachUTF16Unit(text string, visit func(uint16)) {
	for remaining := text; len(remaining) > 0; {
		code, width := stringutil.DecodeJSStringRune(remaining)
		remaining = remaining[width:]
		if code > 0xffff {
			high, low := stringutil.CodePointToSurrogatePair(code)
			visit(uint16(high))
			visit(uint16(low))
		} else {
			visit(uint16(code))
		}
	}
}

func projectStringUnits(files []*ast.SourceFile) []uint16 {
	units := make(map[uint16]struct{})
	add := func(unit uint16) { units[unit] = struct{}{} }
	eachUTF16Unit("undefinedbooleannumberstringbigintsymbolobjectfunction", add)
	var visit func(*ast.Node) bool
	visit = func(node *ast.Node) bool {
		if node.Kind == ast.KindStringLiteral || node.Kind == ast.KindNoSubstitutionTemplateLiteral {
			eachUTF16Unit(node.Text(), add)
		}
		return node.ForEachChild(visit)
	}
	for _, file := range files {
		visit(file.AsNode())
	}
	ordered := make([]uint16, 0, len(units))
	for unit := range units {
		ordered = append(ordered, unit)
	}
	slices.Sort(ordered)
	return ordered
}

func (l *lowerer) stringIndexTable(node *ast.Node) string {
	count := len(l.stringUnits)
	if l.stringIndex {
		return fmt.Sprintf("*__ts_characters[0], %d", count)
	}
	l.stringIndex = true
	units := make([]string, count)
	characters := make([]string, count)
	for index, unit := range l.stringUnits {
		units[index] = strconv.Itoa(int(unit))
		characters[index] = fmt.Sprintf(".{units = *__ts_code_units[%d], length = 1}", index)
	}
	span := l.span(node)
	typ := l.scalarOperation("StringData")
	lines := []emittedLine{
		{span, fmt.Sprintf("__ts_code_units: [%d]u16 = u16.[%s];", count, strings.Join(units, ", "))},
		{span, fmt.Sprintf("__ts_characters: [%d]%s = %s.[%s];", count, typ, typ, strings.Join(characters, ", "))},
	}
	l.aliases = append(l.aliases, emittedAlias{lines: lines})
	return fmt.Sprintf("*__ts_characters[0], %d", count)
}
