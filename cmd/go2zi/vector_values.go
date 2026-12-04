package main

import (
	"fmt"
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"hash/fnv"
	"path"
)

type vectorOption struct {
	owner *module
	elem  types.Type
	node  *ast.TypeSpec
	arg   string
}

func (c *converter) indexVectorOptions() {
	c.vectorOptions = make(map[types.Object]vectorOption)
	var owner *module
	for _, m := range c.modules {
		if m.generated && path.Base(m.source) == "option.zi" && len(m.file.Decls) == 0 {
			if owner != nil {
				return
			}
			owner = m
		}
	}
	if owner == nil {
		return
	}
	for _, file := range c.files {
		m := c.modules[file]
		if m == nil || !m.generated {
			continue
		}
		for _, decl := range file.Decls {
			group, ok := decl.(*ast.GenDecl)
			if !ok || group.Tok != token.TYPE {
				continue
			}
			for _, spec := range group.Specs {
				node, ok := spec.(*ast.TypeSpec)
				if !ok || node.Assign.IsValid() || node.TypeParams != nil || !specializationName(node.Name.Name) {
					continue
				}
				obj := c.object(node.Name)
				named, ok := obj.Type().(*types.Named)
				if !ok || named.NumMethods() != 0 {
					continue
				}
				record, ok := named.Underlying().(*types.Struct)
				if !ok || record.NumFields() != 2 || record.Field(0).Name() != "HasValue" || record.Field(0).Type() != types.Typ[types.Bool] || record.Field(1).Name() != "Value" || record.Field(0).Embedded() || record.Field(1).Embedded() || record.Tag(0) != "" || record.Tag(1) != "" {
					continue
				}
				// Ziran void exports as the Go byte type, so a byte argument may
				// recover either the u8 or the void spelling; the record name
				// disambiguates the original instantiation.
				argument := ""
				for _, candidate := range c.resultArguments(record.Field(1).Type()) {
					hash := fnv.New64a()
					fmt.Fprintf(hash, "option\x00\x00Option(%s", candidate)
					if obj.Name() == fmt.Sprintf("__type_%016x", hash.Sum64()) {
						argument = candidate
						break
					}
				}
				if argument == "" {
					continue
				}
				c.vectorOptions[obj] = vectorOption{owner, record.Field(1).Type(), node, argument}
				c.fields[record.Field(0)] = "has_value"
				c.fields[record.Field(1)] = "value"
			}
		}
	}
}
func (c *converter) vectorOptionName(option vectorOption) string {
	name := "Option"
	if c.active != option.owner {
		alias := c.active.imports[option.owner]
		if alias == "" {
			alias = c.fresh("GoModule_")
			c.active.imports[option.owner] = alias
		}
		name = alias + "." + name
	}
	return name + "(" + c.argumentSpelling(option.elem, option.arg, option.node) + ")"
}
func (c *converter) vectorLookup(stmts []ast.Stmt) int {
	if len(stmts) < 3 {
		return 0
	}
	result, zero := generatedValue(stmts[0])
	if result == nil {
		return 0
	}
	named, ok := types.Unalias(c.object(result).Type()).(*types.Named)
	if !ok {
		return 0
	}
	option, ok := c.vectorOptions[named.Obj()]
	if !ok || !c.zeroValue(zero, named) {
		return 0
	}
	branch, ok := stmts[1].(*ast.IfStmt)
	if !ok || branch.Init != nil || branch.Else != nil {
		return 0
	}
	var owner, index ast.Expr
	operation := "VecPop"
	if condition, ok := branch.Cond.(*ast.BinaryExpr); ok {
		if condition.Op == token.GTR {
			if count, ok := condition.X.(*ast.SelectorExpr); ok && count.Sel.Name == "Count" {
				owner = count.X
			}
		} else if condition.Op == token.LAND {
			left, leftOK := condition.X.(*ast.BinaryExpr)
			right, rightOK := condition.Y.(*ast.BinaryExpr)
			if leftOK && rightOK && left.Op == token.GEQ && right.Op == token.LSS {
				if count, ok := right.Y.(*ast.SelectorExpr); ok && count.Sel.Name == "Count" {
					owner = count.X
					index = left.X
					operation = "VecGet"
				}
			}
		}
	}
	if owner == nil || !c.vectorType(c.info.TypeOf(owner)) {
		return 0
	}
	vector := c.vectors[types.Unalias(c.info.TypeOf(owner)).(*types.Named).Obj()]
	if !types.Identical(vector.elem, option.elem) {
		return 0
	}
	v, r := sourceNode(c.fset, owner), result.Name
	template := fmt.Sprintf(`if %[1]s.Count > 0 {
 %[1]s.Count--
 %[2]s.Value = %[1]s.Data[%[1]s.Count]
 %[2]s.HasValue = true
}`, v, r)
	if index != nil {
		// The exporter stages effectful indices first. Repeated native index
		// expressions must therefore remain constants or unaliased scalar reads.
		if !c.stableScalarRead(index) {
			return 0
		}
		template = fmt.Sprintf(`if %[3]s >= 0 && int64(%[3]s) < %[1]s.Count {
 %[2]s.Value = %[1]s.Data[%[3]s]
 %[2]s.HasValue = true
}`, v, r, sourceNode(c.fset, index))
	}
	if !c.vectorTemplate(stmts[1:2], template) || c.uses[c.object(result)] != c.objectReads(c.object(result), stmts[1:2])+1 || !c.firstStatementRead(c.object(result), stmts[2]) {
		return 0
	}
	args := c.expr(owner)
	if index != nil {
		args += ", " + c.exprAs(index, types.Typ[types.Int64])
	}
	c.bindings[c.object(result)] = binding{name: operation + "(" + args + ")"}
	return 2
}

func (c *converter) vectorClone(stmts []ast.Stmt) int {
	if len(stmts) < 3 {
		return 0
	}
	result, zero := generatedValue(stmts[0])
	if result == nil || c.object(result).Type() != types.Typ[types.Bool] || ident(zero) == nil || c.object(ident(zero)) != types.Universe.Lookup("false") {
		return 0
	}
	assignment, ok := stmts[1].(*ast.AssignStmt)
	if !ok || len(assignment.Rhs) != 1 {
		return 0
	}
	call, ok := assignment.Rhs[0].(*ast.CallExpr)
	if !ok {
		return 0
	}
	closure, ok := call.Fun.(*ast.FuncLit)
	if !ok || len(closure.Body.List) != 3 {
		return 0
	}
	populated, ok := closure.Body.List[1].(*ast.IfStmt)
	if !ok || len(populated.Body.List) != 4 {
		return 0
	}
	condition, ok := populated.Cond.(*ast.BinaryExpr)
	if !ok {
		return 0
	}
	count, ok := condition.X.(*ast.SelectorExpr)
	if !ok || count.Sel.Name != "Count" || !c.vectorType(c.info.TypeOf(count.X)) {
		return 0
	}
	source := count.X
	growth, ok := populated.Body.List[1].(*ast.IfStmt)
	if !ok || len(growth.Body.List) != 9 {
		return 0
	}
	capacity, ok := growth.Body.List[0].(*ast.AssignStmt)
	if !ok || len(capacity.Lhs) != 1 || len(capacity.Rhs) != 1 || ident(capacity.Lhs[0]) == nil {
		return 0
	}
	capField, ok := capacity.Rhs[0].(*ast.SelectorExpr)
	if !ok || capField.Sel.Name != "Capacity" || !c.vectorType(c.info.TypeOf(capField.X)) {
		return 0
	}
	dest := capField.X
	if !types.Identical(c.info.TypeOf(source), c.info.TypeOf(dest)) || !c.addressableVectorOwner(source) || !c.addressableVectorOwner(dest) {
		return 0
	}
	vector := c.vectors[types.Unalias(c.info.TypeOf(dest)).(*types.Named).Obj()]
	if c.containsOwned(vector.elem) {
		return 0
	}
	front, ok := growth.Body.List[3].(*ast.AssignStmt)
	if !ok || len(front.Lhs) != 1 || ident(front.Lhs[0]) == nil {
		return 0
	}
	grown, ok := growth.Body.List[5].(*ast.AssignStmt)
	if !ok || len(grown.Lhs) != 1 || len(grown.Rhs) != 1 || ident(grown.Lhs[0]) == nil {
		return 0
	}
	makeCall, ok := grown.Rhs[0].(*ast.CallExpr)
	if !ok || len(makeCall.Args) != 3 {
		return 0
	}
	d, s, r, k, f, g := sourceNode(c.fset, dest), sourceNode(c.fset, source), result.Name, ident(capacity.Lhs[0]).Name, ident(front.Lhs[0]).Name, ident(grown.Lhs[0]).Name
	template := fmt.Sprintf(`%[3]s = func() (ok bool) {
 defer func() { if recover() != nil { ok = false } }()
 if %[2]s.Count > 0 {
  if %[2]s.Count > 9223372036854775807 - %[1]s.Count { return false }
  if %[1]s.Count + %[2]s.Count > %[1]s.Capacity || %[2]s.Count > int64(len(%[1]s.Data)) {
   %[4]s := %[1]s.Capacity
   if %[4]s < 1 { %[4]s = 8 }
   for %[4]s < %[1]s.Count + %[2]s.Count {
    if %[4]s > 4611686018427387903 { %[4]s = %[1]s.Count + %[2]s.Count; break }
    %[4]s *= 2
   }
   %[5]s := int64(len(%[1]s.Data))
   if %[5]s < %[2]s.Count { %[5]s = %[2]s.Count }
   %[6]s := make(%[7]s, %[5]s, %[4]s)
   copy(%[6]s, %[1]s.Data[:%[1]s.Count])
   %[1]s.Data = %[6]s
   %[1]s.Capacity = %[4]s
  }
  copy(%[1]s.Data[:%[2]s.Count], %[2]s.Data[:%[2]s.Count])
  %[1]s.Count = %[2]s.Count
 }
 return true
}()`, d, s, r, k, f, g, sourceNode(c.fset, makeCall.Args[0]))
	if !c.vectorTemplate(stmts[1:2], template) || c.uses[c.object(result)] != 2 || !c.firstStatementRead(c.object(result), stmts[2]) {
		return 0
	}
	c.bindings[c.object(result)] = binding{name: "VecClone(" + c.expr(dest) + ", " + c.expr(source) + ")"}
	return 2
}

func (c *converter) builderTemporary(stmts []ast.Stmt) int {
	// A TextView argument stages its byte view before the append closure.
	var staging *ast.Ident
	var viewInitial ast.Expr
	if id, exp := generatedValue(stmts[0]); id != nil && byteSlice(c.object(id).Type()) && c.uses[c.object(id)] == 2 && c.usedNames["TextView"] == 0 {
		staging, viewInitial = id, exp
		stmts = stmts[1:]
	}
	staged := 0
	if staging != nil {
		staged = 1
	}
	if len(stmts) < 3 {
		return 0
	}
	result, zero := generatedValue(stmts[0])
	if result == nil {
		return 0
	}
	assignment, ok := stmts[1].(*ast.AssignStmt)
	if !ok || len(assignment.Rhs) != 1 || len(assignment.Lhs) != 1 || !sameExpr(c, assignment.Lhs[0], result) {
		return 0
	}
	call, ok := assignment.Rhs[0].(*ast.CallExpr)
	if !ok {
		return 0
	}
	if c.object(result).Type() == types.Typ[types.Bool] && ident(zero) != nil && c.object(ident(zero)) == types.Universe.Lookup("false") {
		closure, ok := call.Fun.(*ast.FuncLit)
		if !ok || len(closure.Body.List) != 5 {
			return 0
		}
		appendAssign, ok := closure.Body.List[1].(*ast.AssignStmt)
		if !ok || len(appendAssign.Lhs) != 1 || len(appendAssign.Rhs) != 1 {
			return 0
		}
		owner := c.vectorData(appendAssign.Lhs[0])
		if owner == nil || !c.vectorPushOwner(owner) {
			return 0
		}
		vector := c.vectors[types.Unalias(c.info.TypeOf(owner)).(*types.Named).Obj()]
		if vector.elem != types.Typ[types.Uint8] {
			return 0
		}
		appendCall, ok := appendAssign.Rhs[0].(*ast.CallExpr)
		if !ok || len(appendCall.Args) != 2 {
			return 0
		}
		text := appendCall.Args[1]
		if staging != nil {
			call, ok := ast.Unparen(text).(*ast.CallExpr)
			if !ok || c.textViewObject(call) != c.object(staging) {
				return 0
			}
		}
		template := fmt.Sprintf(`%[1]s = func() (ok bool) {
 defer func() { if recover() != nil { ok = false } }()
 %[2]s.Data = append(%[2]s.Data, %[3]s...)
 %[2]s.Count = int64(len(%[2]s.Data))
 %[2]s.Capacity = int64(cap(%[2]s.Data))
 return true
}()`, result.Name, sourceNode(c.fset, owner), sourceNode(c.fset, text))
		if !c.vectorTemplate(stmts[1:2], template) || c.uses[c.object(result)] != 2 || !c.firstStatementRead(c.object(result), stmts[2]) {
			return 0
		}
		argument := ""
		if staging != nil {
			argument = "TextView(" + c.expr(viewInitial) + ")"
		} else {
			argument = c.exprAs(text, types.Typ[types.String])
		}
		c.bindings[c.object(result)] = binding{name: "BuilderAppend(" + c.expr(owner) + ", " + argument + ")"}
		return 2 + staged
	}
	if staging != nil {
		return 0
	}
	value := c.info.Types[zero].Value
	if len(stmts) < 6 || c.object(result).Type() != types.Typ[types.String] || value == nil || value.Kind() != constant.String || constant.StringVal(value) != "" || len(call.Args) != 1 {
		return 0
	}
	view, ok := call.Args[0].(*ast.SliceExpr)
	if !ok {
		return 0
	}
	owner := c.vectorData(view.X)
	if owner == nil || !c.vectorPushOwner(owner) {
		return 0
	}
	vector := c.vectors[types.Unalias(c.info.TypeOf(owner)).(*types.Named).Obj()]
	if vector.elem != types.Typ[types.Uint8] {
		return 0
	}
	template := fmt.Sprintf(`%[1]s = string(%[2]s.Data[:%[2]s.Count])
%[2]s.Data = nil
%[2]s.Capacity = 0
%[2]s.Count = 0`, result.Name, sourceNode(c.fset, owner))
	if !c.vectorTemplate(stmts[1:5], template) || c.uses[c.object(result)] != 2 || !c.firstStatementRead(c.object(result), stmts[5]) {
		return 0
	}
	if id := ident(call.Fun); id == nil || c.object(id) != types.Universe.Lookup("string") {
		return 0
	}
	c.bindings[c.object(result)] = binding{name: "BuilderFinish(" + c.expr(owner) + ")"}
	return 5
}
