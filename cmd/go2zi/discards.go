package main

import (
	"go/ast"
	"go/token"
	"go/types"
)

// The exporter guards an unread declaration immediately after its binding.
// A repeated Zi binding name also receives a guard, even in another scope.
// Other discards are explicit source operations and must survive conversion.
func (c *converter) indexAutomaticUnused(body *ast.BlockStmt) {
	c.autoUnused = make(map[*ast.AssignStmt]bool)
	if !c.active.generated {
		return
	}
	names := make(map[string]int)
	ast.Inspect(body, func(n ast.Node) bool {
		if id, ok := n.(*ast.Ident); ok {
			if obj, ok := c.info.Defs[id].(*types.Var); ok {
				names[c.localName(obj)]++
			}
		}
		return true
	})
	ast.Inspect(body, func(n ast.Node) bool {
		block, ok := n.(*ast.BlockStmt)
		if !ok {
			return true
		}
		for i := 1; i < len(block.List); i++ {
			discard, ok := block.List[i].(*ast.AssignStmt)
			if !ok || discard.Tok != token.ASSIGN || len(discard.Lhs) != 1 || ident(discard.Lhs[0]) == nil || ident(discard.Lhs[0]).Name != "_" || len(discard.Rhs) != 1 || ident(discard.Rhs[0]) == nil {
				continue
			}
			obj, ok := c.object(ident(discard.Rhs[0])).(*types.Var)
			if !ok || obj.Parent() == c.pkg.Scope() {
				continue
			}
			var binding *ast.Ident
			switch previous := block.List[i-1].(type) {
			case *ast.AssignStmt:
				if previous.Tok == token.DEFINE && len(previous.Lhs) == 1 {
					binding = ident(previous.Lhs[0])
				}
			case *ast.DeclStmt:
				if gen, ok := previous.Decl.(*ast.GenDecl); ok && gen.Tok == token.VAR && len(gen.Specs) == 1 {
					if spec, ok := gen.Specs[0].(*ast.ValueSpec); ok && len(spec.Names) == 1 {
						binding = spec.Names[0]
					}
				}
			}
			if binding == nil || c.object(binding) != obj {
				continue
			}
			read := false
			var inspect func(ast.Node)
			inspect = func(node ast.Node) {
				if node == nil {
					return
				}
				ast.Inspect(node, func(inner ast.Node) bool {
					if read || inner == discard {
						return false
					}
					switch e := inner.(type) {
					case *ast.AssignStmt:
						for _, rhs := range e.Rhs {
							inspect(rhs)
						}
						for _, lhs := range e.Lhs {
							if ident(lhs) == nil {
								inspect(lhs)
							}
						}
						return false
					case *ast.SliceExpr:
						if _, array := c.info.TypeOf(e.X).Underlying().(*types.Array); array {
							inspect(e.Low)
							inspect(e.High)
							inspect(e.Max)
							return false
						}
					case *ast.CallExpr:
						if id := ident(e.Fun); id != nil && c.object(id) == types.Universe.Lookup("len") && len(e.Args) == 1 && ident(e.Args[0]) != nil {
							if _, array := c.info.TypeOf(e.Args[0]).Underlying().(*types.Array); array {
								return false
							}
						}
					case *ast.Ident:
						read = c.info.Uses[e] == obj
					}
					return !read
				})
			}
			inspect(body)
			c.autoUnused[discard] = names[c.localName(obj)] > 1 || !read
		}
		return true
	})
}
