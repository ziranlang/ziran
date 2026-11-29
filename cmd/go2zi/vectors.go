package main

import (
	"bytes"
	"fmt"
	"go/ast"
	"go/format"
	"go/parser"
	"go/token"
	"go/types"
	"hash/fnv"
	"path"
	"strings"
)

type vectorRecord struct {
	owner *module
	elem  types.Type
	node  *ast.TypeSpec
}

// Recover only the checked specialization identity and exact exported layout.
// An ordinary record with Data/Count/Capacity remains an ordinary Go record.
func (c *converter) indexVectors() {
	c.vectors = make(map[types.Object]vectorRecord)
	var owner *module
	for _, m := range c.modules {
		if m.generated && path.Base(m.source) == "vec.zi" && len(m.file.Decls) == 0 {
			if owner != nil {
				return
			}
			owner = m
		}
	}
	if owner == nil {
		return
	}
	for _, f := range c.files {
		m := c.modules[f]
		if m == nil || !m.generated {
			continue
		}
		for _, decl := range f.Decls {
			group, ok := decl.(*ast.GenDecl)
			if !ok || group.Tok != token.TYPE {
				continue
			}
			for _, spec := range group.Specs {
				s, ok := spec.(*ast.TypeSpec)
				if !ok || s.Assign.IsValid() || s.TypeParams != nil || !specializationName(s.Name.Name) {
					continue
				}
				obj := c.object(s.Name)
				named, ok := obj.Type().(*types.Named)
				if !ok || named.NumMethods() != 0 {
					continue
				}
				record, ok := named.Underlying().(*types.Struct)
				if !ok || record.NumFields() != 3 {
					continue
				}
				data, ok := record.Field(0).Type().(*types.Slice)
				if !ok || record.Field(0).Name() != "Data" || record.Field(1).Name() != "Count" || record.Field(2).Name() != "Capacity" || record.Field(1).Type() != types.Typ[types.Int64] || record.Field(2).Type() != types.Typ[types.Int64] {
					continue
				}
				valid := true
				for i := 0; i < 3; i++ {
					if record.Field(i).Embedded() || record.Tag(i) != "" {
						valid = false
					}
				}
				arg, ok := c.resultArgument(data.Elem())
				if !ok || !valid {
					continue
				}
				hash := fnv.New64a()
				fmt.Fprintf(hash, "vec\x00\x00Vec(%s", arg)
				if obj.Name() != fmt.Sprintf("__type_%016x", hash.Sum64()) {
					continue
				}
				c.vectors[obj] = vectorRecord{owner, data.Elem(), s}
				c.fields[record.Field(1)] = "count"
				c.fields[record.Field(2)] = "capacity"
			}
		}
	}
}

func (c *converter) vectorName(vector vectorRecord) string {
	name := "Vec"
	if c.active != vector.owner {
		alias := c.active.imports[vector.owner]
		if alias == "" {
			alias = c.fresh("GoModule_")
			c.active.imports[vector.owner] = alias
		}
		name = alias + "." + name
	}
	return name + "(" + c.typename(vector.elem, vector.node) + ")"
}
func (c *converter) restoreVectorTemplates() {
	for _, vector := range c.vectors {
		if strings.TrimSpace(vector.owner.body.String()) == "" {
			vector.owner.body.WriteString("Vec :: struct($T: Type) { data: *T; count: s64; capacity: s64; }\n")
		}
	}
}
func (c *converter) vectorType(t types.Type) bool {
	named, ok := types.Unalias(t).(*types.Named)
	if !ok {
		return false
	}
	_, ok = c.vectors[named.Obj()]
	return ok
}
func (c *converter) vectorData(expr ast.Expr) ast.Expr {
	if expr == nil {
		return nil
	}
	field, ok := ast.Unparen(expr).(*ast.SelectorExpr)
	if !ok || field.Sel.Name != "Data" || !c.vectorType(c.info.TypeOf(field.X)) {
		return nil
	}
	return field.X
}
func sourceNode(set *token.FileSet, node any) string {
	var b bytes.Buffer
	if format.Node(&b, set, node) != nil {
		return ""
	}
	return b.String()
}

// Compare the entire lowering, including growth bounds and builtin identities.
// Template-local identifiers retain their actual spelling; this is validation,
// never relaxed equality of the original and re-exported Go programs.
func (c *converter) vectorTemplate(stmts []ast.Stmt, source string) bool {
	expectedSet := token.NewFileSet()
	file, err := parser.ParseFile(expectedSet, "vector-template.go", "package p\nfunc template(){\n"+source+"\n}", 0)
	if err != nil {
		return false
	}
	expected := file.Decls[0].(*ast.FuncDecl).Body.List
	if len(expected) != len(stmts) {
		return false
	}
	for i, stmt := range stmts {
		if sourceNode(c.fset, stmt) != sourceNode(expectedSet, expected[i]) {
			return false
		}
	}
	valid := true
	for _, stmt := range stmts {
		ast.Inspect(stmt, func(n ast.Node) bool {
			call, ok := n.(*ast.CallExpr)
			if !ok {
				return true
			}
			id := ident(call.Fun)
			if id == nil {
				return true
			}
			switch id.Name {
			case "make", "copy", "append", "len", "cap", "int64":
				if c.object(id) != types.Universe.Lookup(id.Name) {
					valid = false
				}
			}
			return valid
		})
	}
	return valid
}

func (c *converter) vectorTemporary(stmts []ast.Stmt) int {
	if len(c.vectors) == 0 || len(stmts) < 7 {
		return 0
	}
	item, initial := generatedValue(stmts[0])
	result, zero := generatedValue(stmts[1])
	if item == nil || result == nil || ident(zero) == nil || c.object(ident(zero)) != types.Universe.Lookup("false") {
		return 0
	}
	if c.object(result).Type() != types.Typ[types.Bool] || c.uses[c.object(item)] != 1 || c.uses[c.object(result)] != 2 {
		return 0
	}
	grow, ok := stmts[2].(*ast.IfStmt)
	if !ok || grow.Init != nil || grow.Else != nil || len(grow.Body.List) != 7 {
		return 0
	}
	condition, ok := grow.Cond.(*ast.BinaryExpr)
	if !ok || condition.Op != token.GEQ {
		return 0
	}
	count, ok := condition.X.(*ast.SelectorExpr)
	if !ok || count.Sel.Name != "Count" || !c.vectorType(c.info.TypeOf(count.X)) {
		return 0
	}
	owner := count.X
	if !c.addressableVectorOwner(owner) {
		return 0
	}
	capacity, ok := grow.Body.List[0].(*ast.AssignStmt)
	if !ok || len(capacity.Lhs) != 1 || ident(capacity.Lhs[0]) == nil {
		return 0
	}
	grown, ok := grow.Body.List[3].(*ast.AssignStmt)
	if !ok || len(grown.Lhs) != 1 || len(grown.Rhs) != 1 || ident(grown.Lhs[0]) == nil {
		return 0
	}
	makeCall, ok := grown.Rhs[0].(*ast.CallExpr)
	if !ok || len(makeCall.Args) != 3 {
		return 0
	}
	v, k, g := sourceNode(c.fset, owner), ident(capacity.Lhs[0]).Name, ident(grown.Lhs[0]).Name
	template := fmt.Sprintf(`if %[1]s.Count >= %[1]s.Capacity {
%[2]s := %[1]s.Capacity
if %[2]s < 1 { %[2]s = 8 }
for %[2]s < %[1]s.Count + 1 {
if %[2]s > 4611686018427387903 { %[2]s = %[1]s.Count + 1; break }
%[2]s *= 2
}
%[3]s := make(%[4]s, %[1]s.Count, %[2]s)
copy(%[3]s, %[1]s.Data[:%[1]s.Count])
%[1]s.Data = %[3]s
%[1]s.Capacity = %[2]s
}
%[1]s.Data = append(%[1]s.Data[:%[1]s.Count], %[5]s)
%[1]s.Count = int64(len(%[1]s.Data))
%[6]s = true`, v, k, g, sourceNode(c.fset, makeCall.Args[0]), item.Name, result.Name)
	if !c.vectorTemplate(stmts[2:6], template) || !c.firstStatementRead(c.object(result), stmts[6]) {
		return 0
	}
	text := "VecPush(" + c.expr(owner) + ", " + c.exprAs(initial, c.object(item).Type()) + ")"
	c.bindings[c.object(result)] = binding{name: text}
	return 6
}

func (c *converter) addressableVectorOwner(e ast.Expr) bool {
	switch e := ast.Unparen(e).(type) {
	case *ast.Ident:
		obj, ok := c.object(e).(*types.Var)
		if !ok {
			return false
		}
		_, pointer := obj.Type().Underlying().(*types.Pointer)
		return !pointer
	case *ast.SelectorExpr:
		return c.addressableVectorOwner(e.X)
	case *ast.StarExpr:
		// A pointer read before an effectful value expression could observe
		// different storage. Recover its receiver capture separately first.
		return false
	}
	return false
}

func (c *converter) vectorDrop(stmts []ast.Stmt) ast.Expr {
	if len(stmts) < 3 {
		return nil
	}
	var owner ast.Expr
	for i, name := range []string{"Data", "Capacity", "Count"} {
		s, ok := stmts[i].(*ast.AssignStmt)
		if !ok || s.Tok != token.ASSIGN || len(s.Lhs) != 1 || len(s.Rhs) != 1 {
			return nil
		}
		field, ok := ast.Unparen(s.Lhs[0]).(*ast.SelectorExpr)
		if !ok || field.Sel.Name != name || !c.vectorType(c.info.TypeOf(field.X)) {
			return nil
		}
		if i == 0 {
			owner = field.X
			if id := ident(s.Rhs[0]); id == nil || c.object(id) != types.Universe.Lookup("nil") {
				return nil
			}
		} else {
			if !sameExpr(c, owner, field.X) {
				return nil
			}
			if n, ok := intValue(c, s.Rhs[0]); !ok || n != 0 {
				return nil
			}
		}
	}
	return owner
}

func (c *converter) indexVectorCleanups(body *ast.BlockStmt) {
	c.vectorSkipped = make(map[ast.Stmt]bool)
	if !c.active.generated || len(c.vectors) == 0 {
		return
	}
	type cleanup struct {
		decl   ast.Stmt
		groups [][]ast.Stmt
		uses   int
	}
	pointers := make(map[types.Object]*cleanup)
	ast.Inspect(body, func(n ast.Node) bool {
		block, ok := n.(*ast.BlockStmt)
		if !ok {
			return true
		}
		for i, stmt := range block.List {
			id, initial := generatedValue(stmt)
			if id == nil {
				continue
			}
			address, ok := ast.Unparen(initial).(*ast.UnaryExpr)
			if !ok || address.Op != token.AND || ident(address.X) == nil || !c.vectorType(c.info.TypeOf(address.X)) {
				continue
			}
			owner := c.object(ident(address.X))
			if owner == nil || owner.Parent() == c.pkg.Scope() {
				continue
			}
			adjacent := false
			if i > 0 {
				previous, _ := rangeDefinition(block.List[i-1])
				adjacent = previous != nil && c.object(previous) == owner
			}
			parameter := block == body && owner.Pos() < body.Lbrace
			if parameter {
				for _, preceding := range block.List[:i] {
					prior, _ := generatedValue(preceding)
					if prior == nil || pointers[c.object(prior)] == nil {
						parameter = false
						break
					}
				}
			}
			if !adjacent && !parameter {
				continue
			}
			pointers[c.object(id)] = &cleanup{decl: stmt}
		}
		return true
	})
	ast.Inspect(body, func(n ast.Node) bool {
		block, ok := n.(*ast.BlockStmt)
		if !ok {
			return true
		}
		for i := 0; i+2 < len(block.List); i++ {
			owner := c.vectorDrop(block.List[i:])
			if owner == nil {
				continue
			}
			pointer, ok := ast.Unparen(owner).(*ast.StarExpr)
			if !ok || ident(pointer.X) == nil {
				continue
			}
			entry := pointers[c.object(ident(pointer.X))]
			if entry == nil {
				continue
			}
			end := i + 3
			for end+2 < len(block.List) && c.vectorDrop(block.List[end:]) != nil {
				end += 3
			}
			if end < len(block.List) {
				switch block.List[end].(type) {
				case *ast.ReturnStmt, *ast.BranchStmt:
				default:
					continue
				}
			}
			entry.groups = append(entry.groups, block.List[i:i+3])
			entry.uses += 3
			i += 2
		}
		return true
	})
	for obj, entry := range pointers {
		if entry.uses == 0 || entry.uses != c.uses[obj] {
			continue
		}
		c.vectorSkipped[entry.decl] = true
		for _, group := range entry.groups {
			for _, stmt := range group {
				c.vectorSkipped[stmt] = true
			}
		}
	}
}
