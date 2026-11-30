package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"regexp"
	"strconv"
	"strings"
)

// A procedure with several results returns a generated Results__T0__T1
// record: returns become keyed record literals, and each binding becomes a
// results_N_ capture followed by one field projection per named target.
// Recover the multiple-result form only when every use of the record is one
// of those exported shapes. Go keeps no result names, so results are named by
// position.

var resultsBinding = regexp.MustCompile(`^results_[0-9]+_$`)

func (c *converter) indexMultipleResults() {
	c.multipleResults = make(map[types.Object][]types.Type)
	candidates := make(map[types.Object][]types.Type)
	for _, f := range c.files {
		if m := c.modules[f]; m == nil || !m.generated {
			continue
		}
		for _, decl := range f.Decls {
			group, ok := decl.(*ast.GenDecl)
			if !ok || group.Tok != token.TYPE {
				continue
			}
			for _, spec := range group.Specs {
				s, ok := spec.(*ast.TypeSpec)
				if !ok || s.Assign.IsValid() || s.TypeParams != nil || !strings.HasPrefix(s.Name.Name, "Results__") {
					continue
				}
				obj := c.object(s.Name)
				named, ok := obj.Type().(*types.Named)
				if !ok || named.NumMethods() != 0 {
					continue
				}
				record, ok := named.Underlying().(*types.Struct)
				if !ok || record.NumFields() < 2 || record.NumFields() > 16 {
					continue
				}
				var fields []types.Type
				spelling := "Results"
				for i := 0; i < record.NumFields(); i++ {
					field := record.Field(i)
					name, ok := resultSpelling(field.Type())
					if field.Name() != "Value"+strconv.Itoa(i) || field.Embedded() || record.Tag(i) != "" || !ok {
						fields = nil
						break
					}
					fields = append(fields, field.Type())
					spelling += "__" + resultsNormalized(name)
				}
				if fields != nil && spelling == s.Name.Name {
					candidates[obj] = fields
				}
			}
		}
	}
	if len(candidates) == 0 {
		return
	}
	for _, f := range c.files {
		if c.skipped[f] {
			continue
		}
		c.indexResultUses(f, candidates)
	}
	for obj, fields := range candidates {
		c.multipleResults[obj] = fields
		record := obj.Type().Underlying().(*types.Struct)
		for i := 0; i < record.NumFields(); i++ {
			c.fields[record.Field(i)] = "value_" + strconv.Itoa(i)
		}
	}
}

// Context-free Ziran spellings of the scalar, pointer, slice and array types
// whose names the parser folds into the record name.
func resultSpelling(t types.Type) (string, bool) {
	switch t := t.(type) {
	case *types.Basic:
		names := map[types.BasicKind]string{
			types.Bool: "bool", types.Int: "isize", types.Int8: "s8", types.Int16: "s16", types.Int32: "s32", types.Int64: "s64",
			types.Uint: "usize", types.Uint8: "u8", types.Uint16: "u16", types.Uint32: "u32", types.Uint64: "u64",
			types.Float32: "float32", types.Float64: "float64", types.String: "string",
		}
		name, ok := names[t.Kind()]
		return name, ok
	case *types.Pointer:
		name, ok := resultSpelling(t.Elem())
		return "*" + name, ok
	case *types.Slice:
		name, ok := resultSpelling(t.Elem())
		return "[]" + name, ok
	case *types.Array:
		name, ok := resultSpelling(t.Elem())
		return "[" + strconv.FormatInt(t.Len(), 10) + "]" + name, ok
	}
	return "", false
}

func resultsNormalized(spelling string) string {
	var b strings.Builder
	for i := 0; i < len(spelling); i++ {
		ch := spelling[i]
		switch {
		case ch == ' ':
		case ch == '_' || ch >= 'a' && ch <= 'z' || ch >= 'A' && ch <= 'Z' || ch >= '0' && ch <= '9':
			b.WriteByte(ch)
		case ch == '*':
			b.WriteByte('p')
		case ch == '[':
			b.WriteByte('a')
		default:
			b.WriteByte('_')
		}
	}
	return b.String()
}

// Remove a candidate when its record type or fields appear anywhere except a
// procedure result, a complete returned literal or a binding projection.
func (c *converter) indexResultUses(f *ast.File, candidates map[types.Object][]types.Type) {
	allowed := make(map[ast.Node]bool)
	ast.Inspect(f, func(n ast.Node) bool {
		switch n := n.(type) {
		case *ast.FuncDecl:
			if n.Type.Results != nil && len(n.Type.Results.List) == 1 && len(n.Type.Results.List[0].Names) == 0 {
				allowed[n.Type.Results.List[0].Type] = true
			}
		case *ast.ReturnStmt:
			if len(n.Results) == 1 {
				if literal, ok := ast.Unparen(n.Results[0]).(*ast.CompositeLit); ok && c.completeResultsLiteral(literal, candidates) {
					allowed[literal.Type] = true
					for _, element := range literal.Elts {
						allowed[element.(*ast.KeyValueExpr).Key] = true
					}
				}
			}
		case *ast.SelectorExpr:
			if id := ident(n.X); id != nil && resultsBinding.MatchString(id.Name) {
				allowed[n.Sel] = true
			}
		}
		return true
	})
	ast.Inspect(f, func(n ast.Node) bool {
		if allowed[n] {
			return false
		}
		id, ok := n.(*ast.Ident)
		if !ok {
			return true
		}
		obj := c.object(id)
		if obj == nil {
			return true
		}
		if _, candidate := candidates[obj]; candidate && c.info.Defs[id] == nil {
			delete(candidates, obj)
		}
		if field, ok := obj.(*types.Var); ok && field.IsField() {
			for record := range candidates {
				structure := record.Type().Underlying().(*types.Struct)
				for i := 0; i < structure.NumFields(); i++ {
					if structure.Field(i) == field && c.info.Defs[id] == nil {
						delete(candidates, record)
					}
				}
			}
		}
		return true
	})
}

func (c *converter) completeResultsLiteral(literal *ast.CompositeLit, candidates map[types.Object][]types.Type) bool {
	named, ok := types.Unalias(c.info.TypeOf(literal)).(*types.Named)
	if !ok {
		return false
	}
	fields := candidates[named.Obj()]
	if fields == nil {
		fields = c.multipleResults[named.Obj()]
	}
	if fields == nil || len(literal.Elts) != len(fields) {
		return false
	}
	for i, element := range literal.Elts {
		pair, ok := element.(*ast.KeyValueExpr)
		if !ok {
			return false
		}
		key := ident(pair.Key)
		if key == nil || key.Name != "Value"+strconv.Itoa(i) {
			return false
		}
	}
	return true
}

func (c *converter) resultsRecord(t types.Type) []types.Type {
	if t == nil || c.multipleResults == nil {
		return nil
	}
	named, ok := types.Unalias(t).(*types.Named)
	if !ok {
		return nil
	}
	return c.multipleResults[named.Obj()]
}

func (c *converter) resultsSignature(fields []types.Type, node ast.Node) string {
	parts := make([]string, len(fields))
	for i, field := range fields {
		parts[i] = "value_" + strconv.Itoa(i) + ": " + c.typename(field, node)
	}
	return "(" + strings.Join(parts, ", ") + ")"
}

func (c *converter) resultsReturn(s *ast.ReturnStmt) (string, bool) {
	fields := c.resultsRecord(c.resultType)
	if fields == nil || len(s.Results) != 1 {
		return "", false
	}
	literal, ok := ast.Unparen(s.Results[0]).(*ast.CompositeLit)
	if !ok || !c.completeResultsLiteral(literal, nil) {
		return "", false
	}
	parts := make([]string, len(fields))
	for i, element := range literal.Elts {
		parts[i] = c.exprAs(element.(*ast.KeyValueExpr).Value, fields[i])
	}
	return "return " + strings.Join(parts, ", "), true
}

// results_N_ := call; target := results_N_.ValueK ... with every projection
// in field order and the capture used only by them.
func (c *converter) resultsBinding(stmts []ast.Stmt) (string, int) {
	def, ok := stmts[0].(*ast.AssignStmt)
	if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 {
		return "", 0
	}
	capture := ident(def.Lhs[0])
	if capture == nil || !resultsBinding.MatchString(capture.Name) {
		return "", 0
	}
	fields := c.resultsRecord(c.object(capture).Type())
	if fields == nil {
		return "", 0
	}
	if _, call := ast.Unparen(def.Rhs[0]).(*ast.CallExpr); !call {
		return "", 0
	}
	targets := make([]string, len(fields))
	for i := range targets {
		targets[i] = "_"
	}
	operator := token.ILLEGAL
	next, count := 0, 1
	for count < len(stmts) {
		projection, ok := stmts[count].(*ast.AssignStmt)
		if !ok || len(projection.Lhs) != 1 || len(projection.Rhs) != 1 || operator != token.ILLEGAL && projection.Tok != operator {
			break
		}
		selector, ok := ast.Unparen(projection.Rhs[0]).(*ast.SelectorExpr)
		if !ok || !sameExpr(c, selector.X, capture) {
			break
		}
		index, err := strconv.Atoi(strings.TrimPrefix(selector.Sel.Name, "Value"))
		target := ident(projection.Lhs[0])
		if err != nil || index < next || index >= len(fields) || target == nil || target.Name == "_" {
			return "", 0
		}
		if projection.Tok != token.DEFINE && projection.Tok != token.ASSIGN {
			return "", 0
		}
		operator = projection.Tok
		if projection.Tok == token.DEFINE {
			targets[index] = c.localName(c.object(target))
		} else {
			targets[index] = c.expr(target)
		}
		next = index + 1
		count++
	}
	if count == 1 || c.uses[c.object(capture)] != count-1 {
		return "", 0
	}
	op := " := "
	if operator == token.ASSIGN {
		op = " = "
	}
	return strings.Join(targets, ", ") + op + c.expr(def.Rhs[0]), count
}
