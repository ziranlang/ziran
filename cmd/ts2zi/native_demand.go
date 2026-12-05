package main

import (
	"context"
	"slices"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
)

func (view *nativeView) request(path string) {
	if !slices.Contains(view.Symbols, path) {
		view.Symbols = append(view.Symbols, path)
	}
}

// Bind local namespace references with tsgo even before their native module
// has declarations. In particular a shadowing local with the same spelling
// must not widen a native namespace's projection.
func (discovery *nativeDiscovery) symbolViews(ctx context.Context, program *compiler.Program) map[string]map[string]*nativeView {
	views := make(map[string]map[string]*nativeView)
	for _, file := range program.GetSourceFiles() {
		if file.IsDeclarationFile {
			continue
		}
		viewFor := func(spelling string) *nativeView {
			key := discoveredImport{file.FileName(), spelling}
			target := discovery.seeded[key]
			if target == "" {
				target = discovery.targets[key]
			}
			if !nativeSource(target.AsString()) {
				return nil
			}
			entries := views[file.FileName().AsString()]
			if entries == nil {
				entries = make(map[string]*nativeView)
				views[file.FileName().AsString()] = entries
			}
			if entries[spelling] == nil {
				entries[spelling] = &nativeView{Target: target.AsString(), Symbols: []string{}}
			}
			return entries[spelling]
		}
		var check *checker.Checker
		var done func()
		namespaces := make(map[*ast.Symbol]*nativeView)
		namespaceNames := make(map[string]bool)
		for _, node := range file.Statements.Nodes {
			switch node.Kind {
			case ast.KindImportDeclaration:
				decl := node.AsImportDeclaration()
				view := viewFor(decl.ModuleSpecifier.Text())
				if view == nil || decl.ImportClause == nil {
					continue
				}
				clause := decl.ImportClause.AsImportClause()
				if clause.Name() != nil {
					view.request("default")
				}
				bindings := clause.NamedBindings
				if bindings == nil {
					continue
				}
				if bindings.Kind == ast.KindNamespaceImport {
					if check == nil {
						check, done = program.GetTypeCheckerForFile(ctx, file)
					}
					if symbol := check.GetSymbolAtLocation(bindings.Name()); symbol != nil {
						namespaces[symbol] = view
						namespaceNames[bindings.Name().Text()] = true
					}
				} else {
					for _, entry := range bindings.Elements() {
						view.request(entry.PropertyNameOrName().Text())
					}
				}
			case ast.KindExportDeclaration:
				decl := node.AsExportDeclaration()
				if decl.ModuleSpecifier == nil {
					continue
				}
				if view := viewFor(decl.ModuleSpecifier.Text()); view != nil {
					if decl.ExportClause == nil || decl.ExportClause.Kind == ast.KindNamespaceExport {
						view.request("")
					} else {
						for _, entry := range decl.ExportClause.Elements() {
							view.request(entry.PropertyNameOrName().Text())
						}
					}
				}
			}
		}
		var visit ast.Visitor
		visit = func(node *ast.Node) bool {
			if node.Kind == ast.KindImportDeclaration {
				return false
			}
			if node.Kind == ast.KindExportSpecifier && len(namespaces) != 0 {
				if view := namespaces[check.GetExportSpecifierLocalTargetSymbol(node)]; view != nil {
					view.request("")
				}
			}
			if node.Kind == ast.KindImportType {
				imported := node.AsImportTypeNode()
				if imported.Argument.Kind == ast.KindLiteralType {
					literal := imported.Argument.AsLiteralTypeNode().Literal
					if literal.Kind == ast.KindStringLiteral {
						if view := viewFor(literal.Text()); view != nil {
							view.request(nativeQualifiedPath(imported.Qualifier))
						}
					}
				}
			}
			if node.Kind == ast.KindIdentifier && namespaceNames[node.Text()] {
				symbol := check.GetSymbolAtLocation(node)
				if node.Parent != nil && node.Parent.Kind == ast.KindShorthandPropertyAssignment {
					symbol = check.GetShorthandAssignmentValueSymbol(node.Parent)
				}
				if view := namespaces[symbol]; view != nil {
					view.request(nativeMemberPath(check, node))
				}
			}
			return node.ForEachChild(visit)
		}
		file.ForEachChild(visit)
		if done != nil {
			done()
		}
	}
	for _, entries := range views {
		for _, view := range entries {
			slices.Sort(view.Symbols)
		}
	}
	return views
}

func nativeQualifiedPath(node *ast.Node) string {
	if node == nil {
		return ""
	}
	if node.Kind == ast.KindQualifiedName {
		name := node.AsQualifiedName()
		return nativeQualifiedPath(name.Left) + "." + name.Right.Text()
	}
	return node.Text()
}

func nativeMemberPath(check *checker.Checker, node *ast.Node) string {
	var members []string
	for node.Parent != nil {
		parent := node.Parent
		switch parent.Kind {
		case ast.KindParenthesizedExpression:
			node = parent
			continue
		case ast.KindPropertyAccessExpression:
			if parent.Expression() == node {
				members = append(members, parent.Name().Text())
				node = parent
				continue
			}
		case ast.KindQualifiedName:
			if parent.AsQualifiedName().Left == node {
				members = append(members, parent.AsQualifiedName().Right.Text())
				node = parent
				continue
			}
		case ast.KindElementAccessExpression:
			access := parent.AsElementAccessExpression()
			if access.Expression == node {
				key := check.GetTypeAtLocation(access.ArgumentExpression)
				if key != nil && key.Flags()&checker.TypeFlagsStringLiteral != 0 {
					members = append(members, key.AsLiteralType().Value().(string))
					node = parent
					continue
				}
			}
		}
		break
	}
	return strings.Join(members, ".")
}
