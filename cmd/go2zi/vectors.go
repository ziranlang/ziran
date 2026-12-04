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
)

type vectorRecord struct {
	owner *module
	elem  types.Type
	node  *ast.TypeSpec
	arg   string
}

// Recover only the checked specialization identity and exact exported layout.
// An ordinary record with Data/Count/Capacity remains an ordinary Go record.
func (c *converter) indexVectors() {
	c.vectors = make(map[types.Object]vectorRecord)
	var owner *module
	for _, m := range c.modules {
		if m.generated && path.Base(m.source) == "vec.zi" {
			if owner != nil {
				return
			}
			owner = m
		}
	}
	if owner == nil {
		return
	}
	for _, binding := range c.bindings {
		if binding.module == owner && binding.name == "Vec" {
			return
		}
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
				if !valid {
					continue
				}
				// Ziran void exports as the Go byte type, so a byte argument
				// recovers either the u8 or the void spelling; the record name
				// disambiguates the original instantiation.
				arg := ""
				for _, candidate := range c.resultArguments(data.Elem()) {
					hash := fnv.New64a()
					fmt.Fprintf(hash, "vec\x00\x00Vec(%s", candidate)
					if obj.Name() == fmt.Sprintf("__type_%016x", hash.Sum64()) {
						arg = candidate
						break
					}
				}
				if arg == "" {
					continue
				}
				c.vectors[obj] = vectorRecord{owner, data.Elem(), s, arg}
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
	return name + "(" + c.argumentSpelling(vector.elem, vector.arg, vector.node) + ")"
}
func (c *converter) restoreVectorTemplates() {
	restored := make(map[*module]bool)
	for _, vector := range c.vectors {
		if !restored[vector.owner] {
			vector.owner.body.WriteString("Vec :: struct($T: Type) { data: *T; count: s64; capacity: s64; }\n")
			restored[vector.owner] = true
		}
	}
	for _, option := range c.vectorOptions {
		if !restored[option.owner] {
			option.owner.body.WriteString("Option :: struct($T: Type) { has_value: bool; value: T; }\n")
			restored[option.owner] = true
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
			id, ok := n.(*ast.Ident)
			if !ok {
				return true
			}
			switch id.Name {
			case "make", "copy", "append", "len", "cap", "int64", "recover", "bool", "nil", "true", "false":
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
	if len(c.vectors) == 0 || len(stmts) < 6 {
		return 0
	}
	item, initial := generatedValue(stmts[0])
	result, zero := generatedValue(stmts[1])
	if item == nil || result == nil || ident(zero) == nil || c.object(ident(zero)) != types.Universe.Lookup("false") || c.object(result).Type() != types.Typ[types.Bool] {
		return 0
	}
	start, ok := stmts[2].(*ast.AssignStmt)
	if !ok || start.Tok != token.ASSIGN || len(start.Lhs) != 1 || len(start.Rhs) != 1 || !sameExpr(c, start.Lhs[0], result) {
		return 0
	}
	condition, ok := start.Rhs[0].(*ast.BinaryExpr)
	if !ok || condition.Op != token.LSS {
		return 0
	}
	count, ok := condition.X.(*ast.SelectorExpr)
	if !ok || count.Sel.Name != "Count" || !c.vectorType(c.info.TypeOf(count.X)) || (!c.vectorPushOwner(count.X) && !c.vectorIndexedPushOwner(count.X, initial)) {
		return 0
	}
	owner := count.X
	vector := c.vectors[types.Unalias(c.info.TypeOf(owner)).(*types.Named).Obj()]
	if !types.Identical(vector.elem, c.object(item).Type()) {
		return 0
	}
	grow, ok := stmts[3].(*ast.IfStmt)
	if !ok || len(grow.Body.List) != 1 {
		return 0
	}
	assign, ok := grow.Body.List[0].(*ast.AssignStmt)
	if !ok || len(assign.Rhs) != 1 {
		return 0
	}
	call, ok := assign.Rhs[0].(*ast.CallExpr)
	if !ok {
		return 0
	}
	closure, ok := call.Fun.(*ast.FuncLit)
	if !ok || len(closure.Body.List) != 10 {
		return 0
	}
	capacity, ok := closure.Body.List[2].(*ast.AssignStmt)
	if !ok || len(capacity.Lhs) != 1 || ident(capacity.Lhs[0]) == nil {
		return 0
	}
	grown, ok := closure.Body.List[5].(*ast.AssignStmt)
	if !ok || len(grown.Lhs) != 1 || len(grown.Rhs) != 1 || ident(grown.Lhs[0]) == nil {
		return 0
	}
	makeCall, ok := grown.Rhs[0].(*ast.CallExpr)
	if !ok || len(makeCall.Args) != 3 {
		return 0
	}
	v, k, g := sourceNode(c.fset, owner), ident(capacity.Lhs[0]).Name, ident(grown.Lhs[0]).Name
	template := fmt.Sprintf(`%[6]s = %[1]s.Count < %[1]s.Capacity
if !%[6]s {
 %[6]s = func() (ok bool) {
  defer func() { if recover() != nil { ok = false } }()
  if %[1]s.Count == 9223372036854775807 { return false }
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
  return true
 }()
}
if %[6]s {
 %[1]s.Data = append(%[1]s.Data[:%[1]s.Count], %[5]s)
 %[1]s.Count = int64(len(%[1]s.Data))
}`, v, k, g, sourceNode(c.fset, makeCall.Args[0]), item.Name, result.Name)
	if !c.vectorTemplate(stmts[2:5], template) {
		return 0
	}
	consumed := 5
	if c.containsOwned(vector.elem) {
		failure, ok := stmts[5].(*ast.IfStmt)
		if !ok || failure.Init != nil || failure.Else != nil {
			return 0
		}
		negation, ok := failure.Cond.(*ast.UnaryExpr)
		if !ok || negation.Op != token.NOT || !sameExpr(c, negation.X, result) || c.ownedSequence(vector.elem, item, failure.Body.List, false) != len(failure.Body.List) || len(failure.Body.List) == 0 {
			return 0
		}
		consumed++
	}
	if len(stmts) <= consumed || c.uses[c.object(item)] != c.objectReads(c.object(item), stmts[2:consumed]) || c.uses[c.object(result)] != c.objectReads(c.object(result), stmts[2:consumed])+1 || !c.firstStatementRead(c.object(result), stmts[consumed]) {
		return 0
	}
	c.bindings[c.object(result)] = binding{name: "VecPush(" + c.expr(owner) + ", " + c.exprAs(initial, c.object(item).Type()) + ")"}
	return consumed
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
	case *ast.IndexExpr:
		// A statically valid fixed-array index cannot panic or move ahead of
		// an effectful pushed value. Dynamic indices need receiver staging.
		array, ok := c.info.TypeOf(e.X).Underlying().(*types.Array)
		index, constant := intValue(c, e.Index)
		return ok && constant && index >= 0 && index < array.Len() && c.addressableVectorOwner(e.X)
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
		owner  types.Object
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
			if owner == nil || c.packageObject(owner) {
				continue
			}
			adjacent := false
			previousIndex := i - 1
			// Repeated local names receive an exporter-owned unused guard.
			// Explicit discards and other intervening statements stay barriers.
			for previousIndex >= 0 {
				discard, ok := block.List[previousIndex].(*ast.AssignStmt)
				if !ok || !c.autoUnused[discard] {
					break
				}
				previousIndex--
			}
			if previousIndex >= 0 {
				previous, _ := rangeDefinition(block.List[previousIndex])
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
			if adjacent || parameter {
				pointers[c.object(id)] = &cleanup{decl: stmt, owner: owner}
			}
		}
		return true
	})
	// A cleanup group must cover the complete owned root and belong to a tail
	// consisting only of complete groups followed by return/break/continue/end.
	groupAt := func(stmts []ast.Stmt) (ast.Expr, int, *cleanup) {
		place := c.ownedPlace(stmts)
		if place == nil {
			return nil, 0, nil
		}
		root := storageRoot(place)
		var entry *cleanup
		switch root := root.(type) {
		case *ast.StarExpr:
			if id := ident(root.X); id != nil {
				entry = pointers[c.object(id)]
			}
			if entry == nil {
				return nil, 0, nil
			}
		case *ast.Ident:
			obj, ok := c.object(root).(*types.Var)
			if !ok || obj.Parent() == nil || c.packageObject(obj) || c.vectorType(obj.Type()) {
				return nil, 0, nil
			}
		default:
			return nil, 0, nil
		}
		typ := c.info.TypeOf(root)
		count := c.ownedSequence(typ, root, stmts, false)
		return root, count, entry
	}
	ast.Inspect(body, func(n ast.Node) bool {
		block, ok := n.(*ast.BlockStmt)
		if !ok {
			return true
		}
		for i := 0; i < len(block.List); i++ {
			root, count, entry := groupAt(block.List[i:])
			if count == 0 {
				continue
			}
			end := i + count
			for end < len(block.List) {
				_, next, _ := groupAt(block.List[end:])
				if next == 0 {
					break
				}
				end += next
			}
			if end < len(block.List) {
				switch exit := block.List[end].(type) {
				case *ast.ReturnStmt:
					// The exporter computes return values before cleanup. A
					// remaining field read or call can still observe the reset.
					staged := true
					for _, result := range exit.Results {
						if ident(result) == nil && c.info.Types[result].Value == nil {
							staged = false
							break
						}
					}
					if !staged {
						continue
					}
				case *ast.BranchStmt:
					if exit.Tok != token.BREAK && exit.Tok != token.CONTINUE {
						continue
					}
				default:
					continue
				}
			}
			owner := c.object(ident(root))
			if entry != nil {
				owner = entry.owner
			}
			if owner != nil && c.objectReads(owner, block.List[end:]) != 0 {
				continue
			}
			group := block.List[i : i+count]
			if entry != nil {
				entry.groups = append(entry.groups, group)
				pointer := ast.Unparen(root).(*ast.StarExpr)
				entry.uses += c.objectReads(c.object(ident(pointer.X)), group)
			} else {
				for _, stmt := range group {
					c.vectorSkipped[stmt] = true
				}
			}
			i += count - 1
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
