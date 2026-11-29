package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"maps"
	"path"
	"strings"
)

// The emitter prefixes same-named records with their declaring module. Both
// records must be present before that inverse is unambiguous. Restoring their
// source names also restores generic hashes that depend on declaration identity.
func (c *converter) recoverRecordNames() {
	groups := make(map[string][]types.Object)
	for obj, b := range c.bindings {
		if _, typeName := obj.(*types.TypeName); !typeName || b.module == nil || !b.module.generated {
			continue
		}
		if _, record := obj.Type().Underlying().(*types.Struct); !record {
			continue
		}
		prefix := strings.TrimSuffix(path.Base(b.module.source), ".zi") + "_"
		if name, ok := strings.CutPrefix(obj.Name(), prefix); ok && name != "" {
			groups[name] = append(groups[name], obj)
		}
	}
	for name, objects := range groups {
		if len(objects) < 2 || c.pkg.Scope().Lookup(name) != nil {
			continue
		}
		for _, obj := range objects {
			b := c.bindings[obj]
			b.name = c.safeName(name)
			c.bindings[obj] = b
		}
	}
}

// Map and Option templates have no standalone Go declaration: only checked
// specializations survive. Restore their erased owner when the package
// contains that empty generated module and a typed operation requires it.
func (c *converter) restoreMapTemplates() {
	needed := make(map[string]bool)
	for _, m := range c.modules {
		for name := range m.stdlib {
			needed[name] = true
		}
	}
	for _, m := range c.modules {
		if !m.generated || strings.TrimSpace(m.body.String()) != "" {
			continue
		}
		switch strings.TrimSuffix(path.Base(m.source), ".zi") {
		case "map_go":
			if needed["map_go"] {
				m.body.WriteString("Map :: struct($K: Type, $V: Type) { key: K; value: V; }\n")
			}
		case "option":
			if needed["option"] {
				m.body.WriteString("Option :: struct($T: Type) { has_value: bool; value: T; }\n")
			}
		}
	}
}

// This recognizes the result record only at the typed comma-ok assignment.
// An unrelated record with two similarly named fields keeps its own identity.
func (c *converter) mapOptionResult(s *ast.AssignStmt) (types.Object, types.Type) {
	if s.Tok != token.ASSIGN || len(s.Lhs) != 2 || len(s.Rhs) != 1 {
		return nil, nil
	}
	index, ok := ast.Unparen(s.Rhs[0]).(*ast.IndexExpr)
	if !ok {
		return nil, nil
	}
	m, ok := c.info.TypeOf(index.X).Underlying().(*types.Map)
	if !ok {
		return nil, nil
	}
	value, ok := ast.Unparen(s.Lhs[0]).(*ast.SelectorExpr)
	if !ok || value.Sel.Name != "Value" {
		return nil, nil
	}
	has, ok := ast.Unparen(s.Lhs[1]).(*ast.SelectorExpr)
	if !ok || has.Sel.Name != "HasValue" {
		return nil, nil
	}
	owner := ident(value.X)
	other := ident(has.X)
	if owner == nil || other == nil || c.object(owner) != c.object(other) {
		return nil, nil
	}
	named, ok := types.Unalias(c.info.TypeOf(owner)).(*types.Named)
	if !ok {
		return nil, nil
	}
	record, ok := named.Underlying().(*types.Struct)
	if !ok || record.NumFields() != 2 || record.Field(0).Name() != "HasValue" ||
		record.Field(1).Name() != "Value" || record.Field(0).Embedded() || record.Field(1).Embedded() ||
		record.Tag(0) != "" || record.Tag(1) != "" ||
		!types.Identical(record.Field(0).Type(), types.Typ[types.Bool]) ||
		!types.Identical(record.Field(1).Type(), m.Elem()) {
		return nil, nil
	}
	return named.Obj(), m.Elem()
}

func (c *converter) indexMapOptions(f *ast.File) {
	ast.Inspect(f, func(n ast.Node) bool {
		if s, ok := n.(*ast.AssignStmt); ok {
			if obj, elem := c.mapOptionResult(s); obj != nil {
				c.mapOptions[obj] = elem
				record := obj.Type().Underlying().(*types.Struct)
				c.fields[record.Field(0)] = "has_value"
				c.fields[record.Field(1)] = "value"
			}
		}
		return true
	})
}

func (c *converter) mapCall(name string, args ...string) string {
	c.active.stdlib["map_go"] = true
	return name + "(" + strings.Join(args, ", ") + ")"
}

func (c *converter) mapTemporary(stmts []ast.Stmt, out io.Writer, depth int) int {
	if n := c.mapRead(stmts); n != 0 {
		return n
	}
	if n, text := c.mapWrite(stmts); n != 0 {
		writeLine(out, depth, text+";")
		return n
	}
	return 0
}

func (c *converter) mapRead(stmts []ast.Stmt) int {
	if len(stmts) < 2 {
		return 0
	}
	source, expression := generatedValue(stmts[0])
	if source == nil {
		return 0
	}
	m, ok := c.object(source).Type().Underlying().(*types.Map)
	if !ok {
		return 0
	}
	sourceObject := c.object(source)
	finish := func(result *ast.Ident, count, uses int, operation string, args ...string) int {
		if result == nil || len(stmts) <= count || c.uses[c.object(result)] != uses ||
			!c.firstStatementRead(c.object(result), stmts[count]) {
			return 0
		}
		c.bindings[c.object(result)] = binding{name: c.mapCall(operation, args...)}
		return count
	}
	// MapCount stages one map and an explicitly signed 64-bit length.
	if result, value := generatedValue(stmts[1]); result != nil && c.uses[sourceObject] == 1 {
		if cast, ok := ast.Unparen(value).(*ast.CallExpr); ok && len(cast.Args) == 1 &&
			c.info.Types[cast.Fun].IsType() && types.Identical(c.info.TypeOf(cast), types.Typ[types.Int64]) {
			if call, ok := ast.Unparen(cast.Args[0]).(*ast.CallExpr); ok && len(call.Args) == 1 &&
				ident(call.Fun) != nil && c.object(ident(call.Fun)) == types.Universe.Lookup("len") && sameExpr(c, call.Args[0], source) {
				return finish(result, 2, 1, "MapCount", c.exprAs(expression, sourceObject.Type()))
			}
		}
	}
	if n := c.mapKeys(stmts, source, expression, m.Key()); n != 0 {
		return n
	}
	if len(stmts) < 4 || c.uses[sourceObject] != 1 {
		return 0
	}
	key, keyValue := generatedValue(stmts[1])
	result, resultValue := generatedValue(stmts[2])
	if key == nil || result == nil || c.uses[c.object(key)] != 1 || !types.Identical(c.object(key).Type(), m.Key()) {
		return 0
	}
	mapArgument := c.exprAs(expression, sourceObject.Type())
	keyArgument := c.exprAs(keyValue, m.Key())
	if index, ok := ast.Unparen(resultValue).(*ast.IndexExpr); ok &&
		sameExpr(c, index.X, source) && sameExpr(c, index.Index, key) && types.Identical(c.object(result).Type(), m.Elem()) {
		return finish(result, 3, 1, "MapGet", mapArgument, keyArgument)
	}
	assign, ok := stmts[3].(*ast.AssignStmt)
	if !ok || assign.Tok != token.ASSIGN || len(assign.Rhs) != 1 || len(assign.Lhs) != 2 {
		return 0
	}
	index, ok := ast.Unparen(assign.Rhs[0]).(*ast.IndexExpr)
	if !ok || !sameExpr(c, index.X, source) || !sameExpr(c, index.Index, key) {
		return 0
	}
	if blank := ident(assign.Lhs[0]); blank != nil && blank.Name == "_" && sameExpr(c, assign.Lhs[1], result) &&
		types.Identical(c.object(result).Type(), types.Typ[types.Bool]) &&
		c.info.Types[resultValue].Value != nil && c.info.Types[resultValue].Value.String() == "false" {
		return finish(result, 4, 2, "MapContains", mapArgument, keyArgument)
	}
	if option, elem := c.mapOptionResult(assign); option != nil && c.zeroValue(resultValue, c.object(result).Type()) &&
		types.Identical(elem, m.Elem()) && types.Identical(option.Type(), c.object(result).Type()) {
		owner := assign.Lhs[0].(*ast.SelectorExpr)
		if sameExpr(c, owner.X, result) {
			return finish(result, 4, 3, "MapLookup", mapArgument, keyArgument)
		}
	}
	return 0
}

func (c *converter) mapKeys(stmts []ast.Stmt, source *ast.Ident, expression ast.Expr, keyType types.Type) int {
	if len(stmts) < 4 || c.uses[c.object(source)] != 2 {
		return 0
	}
	result, value := generatedValue(stmts[1])
	if result == nil || c.uses[c.object(result)] != 3 {
		return 0
	}
	slice, ok := c.object(result).Type().Underlying().(*types.Slice)
	if !ok || !types.Identical(slice.Elem(), keyType) {
		return 0
	}
	call, ok := ast.Unparen(value).(*ast.CallExpr)
	if !ok || ident(call.Fun) == nil || c.object(ident(call.Fun)) != types.Universe.Lookup("make") || len(call.Args) != 3 {
		return 0
	}
	zero, ok := intValue(c, call.Args[1])
	if !ok || zero != 0 {
		return 0
	}
	length, ok := ast.Unparen(call.Args[2]).(*ast.CallExpr)
	if !ok || ident(length.Fun) == nil || c.object(ident(length.Fun)) != types.Universe.Lookup("len") || len(length.Args) != 1 || !sameExpr(c, length.Args[0], source) {
		return 0
	}
	loop, ok := stmts[2].(*ast.RangeStmt)
	if !ok || loop.Tok != token.DEFINE || loop.Value != nil || !sameExpr(c, loop.X, source) || len(loop.Body.List) != 1 {
		return 0
	}
	key := ident(loop.Key)
	if key == nil || c.uses[c.object(key)] != 1 {
		return 0
	}
	assign, ok := loop.Body.List[0].(*ast.AssignStmt)
	if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 || !sameExpr(c, assign.Lhs[0], result) {
		return 0
	}
	appendCall, ok := ast.Unparen(assign.Rhs[0]).(*ast.CallExpr)
	if !ok || ident(appendCall.Fun) == nil || c.object(ident(appendCall.Fun)) != types.Universe.Lookup("append") || appendCall.Ellipsis.IsValid() || len(appendCall.Args) != 2 || !sameExpr(c, appendCall.Args[0], result) || !sameExpr(c, appendCall.Args[1], key) {
		return 0
	}
	if !c.firstStatementRead(c.object(result), stmts[3]) {
		return 0
	}
	c.bindings[c.object(result)] = binding{name: c.mapCall("MapKeys", c.exprAs(expression, c.object(source).Type()))}
	return 3
}

func (c *converter) mapWrite(stmts []ast.Stmt) (count int, text string) {
	if len(stmts) < 2 {
		return 0, ""
	}
	previous := maps.Clone(c.bindings)
	defer func() {
		if count == 0 {
			c.bindings = previous
		}
	}()
	source, expression := generatedValue(stmts[0])
	if source == nil {
		return 0, ""
	}
	if _, ok := c.object(source).Type().Underlying().(*types.Map); ok && c.uses[c.object(source)] == 1 {
		if call := oneCall(stmts[1]); call != nil && ident(call.Fun) != nil && c.object(ident(call.Fun)) == types.Universe.Lookup("clear") && len(call.Args) == 1 && sameExpr(c, call.Args[0], source) {
			return 2, c.mapCall("MapClear", c.exprAs(expression, c.object(source).Type()))
		}
		if len(stmts) >= 3 {
			key, keyValue := generatedValue(stmts[1])
			call := oneCall(stmts[2])
			if key != nil && c.uses[c.object(key)] == 1 && call != nil && ident(call.Fun) != nil && c.object(ident(call.Fun)) == types.Universe.Lookup("delete") && len(call.Args) == 2 && sameExpr(c, call.Args[0], source) && sameExpr(c, call.Args[1], key) {
				return 3, c.mapCall("MapDelete", c.exprAs(expression, c.object(source).Type()), c.exprAs(keyValue, c.object(key).Type()))
			}
		}
		return 0, ""
	}
	pointer, ok := c.object(source).Type().Underlying().(*types.Pointer)
	if !ok {
		return 0, ""
	}
	m, ok := pointer.Elem().Underlying().(*types.Map)
	if !ok {
		return 0, ""
	}
	address, ok := ast.Unparen(expression).(*ast.UnaryExpr)
	if !ok || address.Op != token.AND {
		return 0, ""
	}
	if c.uses[c.object(source)] == 2 && c.mapInitGuard(stmts[1], source, pointer.Elem()) {
		return 2, c.mapCall("MapInit", c.expr(address.X))
	}
	if c.uses[c.object(source)] != 3 || len(stmts) < 5 {
		return 0, ""
	}
	key, keyValue := generatedValue(stmts[1])
	if key == nil || c.uses[c.object(key)] != 1 || !types.Identical(c.object(key).Type(), m.Key()) {
		return 0, ""
	}
	i := 2
	for i < len(stmts) {
		if n := c.mapRead(stmts[i:]); n != 0 {
			i += n
			continue
		}
		break
	}
	if i+2 >= len(stmts) {
		return 0, ""
	}
	value, valueExpression := generatedValue(stmts[i])
	if value == nil || c.uses[c.object(value)] != 1 || !types.Identical(c.object(value).Type(), m.Elem()) || !c.mapInitGuard(stmts[i+1], source, pointer.Elem()) {
		return 0, ""
	}
	assign, ok := stmts[i+2].(*ast.AssignStmt)
	if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 || !sameExpr(c, assign.Rhs[0], value) {
		return 0, ""
	}
	index, ok := ast.Unparen(assign.Lhs[0]).(*ast.IndexExpr)
	if !ok || !c.mapPointerRead(index.X, source) || !sameExpr(c, index.Index, key) {
		return 0, ""
	}
	return i + 3, c.mapCall("MapSet", c.expr(address.X), c.exprAs(keyValue, m.Key()), c.exprAs(valueExpression, m.Elem()))
}

func (c *converter) mapPointerRead(e ast.Expr, pointer *ast.Ident) bool {
	star, ok := ast.Unparen(e).(*ast.StarExpr)
	return ok && sameExpr(c, star.X, pointer)
}

func (c *converter) mapInitGuard(stmt ast.Stmt, pointer *ast.Ident, typ types.Type) bool {
	guard, ok := stmt.(*ast.IfStmt)
	if !ok || guard.Init != nil || guard.Else != nil || len(guard.Body.List) != 1 {
		return false
	}
	condition, ok := ast.Unparen(guard.Cond).(*ast.BinaryExpr)
	if !ok || condition.Op != token.EQL || !c.mapPointerRead(condition.X, pointer) || ident(condition.Y) == nil || c.object(ident(condition.Y)) != types.Universe.Lookup("nil") {
		return false
	}
	assign, ok := guard.Body.List[0].(*ast.AssignStmt)
	if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 || !c.mapPointerRead(assign.Lhs[0], pointer) {
		return false
	}
	call, ok := ast.Unparen(assign.Rhs[0]).(*ast.CallExpr)
	return ok && ident(call.Fun) != nil && c.object(ident(call.Fun)) == types.Universe.Lookup("make") && len(call.Args) == 1 && types.Identical(c.info.TypeOf(call), typ)
}
