package main

import (
	"bytes"
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"io"
)

func (c *converter) nativeRange(s *ast.RangeStmt, out io.Writer, depth int) bool {
	if c.active.generated {
		return false
	}
	if m := nativeMapType(c.info.TypeOf(s.X)); m != nil {
		return c.managedMapRange(s, m, nil, out, depth)
	}
	if basic, ok := c.info.TypeOf(s.X).Underlying().(*types.Basic); ok && basic.Info()&types.IsInteger != 0 {
		return c.nativeIntegerRange(s, nil, out, depth)
	}
	t := c.info.TypeOf(s.X).Underlying()
	array, isArray := t.(*types.Array)
	_, isSlice := t.(*types.Slice)
	basic, isBasic := t.(*types.Basic)
	isString := isBasic && basic.Info()&types.IsString != 0
	if !isArray && !isSlice && !isString {
		return false
	}
	if s.Tok != token.DEFINE && s.Tok != token.ASSIGN && s.Key != nil {
		c.fail(s, "range bindings require declaration or assignment")
		return true
	}
	for _, e := range []ast.Expr{s.Key, s.Value} {
		if e != nil && ident(e) == nil {
			c.fail(e, "range assignment to a compound target requires checked simultaneous assignment")
			return true
		}
	}
	emit := func(d int, text string) { writeLine(out, d, text) }
	bind := func(e ast.Expr, value string) {
		if e == nil || ident(e).Name == "_" {
			return
		}
		id := ident(e)
		op := " = "
		if s.Tok == token.DEFINE {
			op = " := "
		}
		if e == s.Key || isString {
			value = "cast(" + c.typename(c.object(id).Type(), id) + ")(" + value + ")"
		}
		if s.Tok == token.DEFINE && c.managedHeapBind(c.object(id), value, out, depth+1) {
			return
		}
		emit(depth+1, c.expr(id)+op+value)
	}
	wantValue := s.Value != nil && ident(s.Value).Name != "_"
	source := ""
	count := ""
	evaluate := true
	if isArray && !wantValue {
		evaluate = false
		ast.Inspect(s.X, func(n ast.Node) bool {
			switch x := n.(type) {
			case *ast.CallExpr:
				evaluate = true
			case *ast.UnaryExpr:
				if x.Op == token.ARROW {
					evaluate = true
				}
			}
			return true
		})
	}
	emit(depth, "{")
	depth++
	if evaluate {
		source = c.fresh("go_range_source_")
		emit(depth, source+" := "+c.managedRoot(c.expr(s.X), c.info.TypeOf(s.X)))
	}
	if isArray {
		count = fmt.Sprint(array.Len())
	} else {
		count = source + ".count"
	}
	index := c.fresh("go_range_index_")
	if isString {
		c.active.moduleImports = append(c.active.moduleImports, "std/utf8")
		emit(depth, index+": s64 = 0")
		emit(depth, c.loopPrefix(s.For)+"while "+index+" < "+count+" {")
		end := c.fresh("go_range_end_")
		point := c.fresh("go_range_rune_")
		at := c.fresh("go_range_at_")
		emit(depth+1, at+" := "+index)
		emit(depth+1, end+" := "+index+" + 4")
		emit(depth+1, "if "+end+" > "+count+" { "+end+" = "+count+" }")
		emit(depth+1, point+" := Decode("+source+"["+index+":"+end+"], 0)")
		emit(depth+1, index+" += "+point+".after")
		bind(s.Key, at)
		bind(s.Value, point+".value")
	} else {
		emit(depth, c.loopPrefix(s.For)+"for "+index+": cast(s64)0..cast(s64)("+count+") - 1 {")
		bind(s.Key, index)
		if wantValue {
			value := source + "[" + index + "]"
			if isSlice && c.managed != nil {
				value = source + ".data[" + index + "]"
			}
			bind(s.Value, value)
		}
	}
	if c.managed != nil && c.managed.frame != nil {
		var roots bytes.Buffer
		for _, e := range []ast.Expr{s.Key, s.Value} {
			if id := ident(e); id != nil {
				c.managedBinding(c.object(id), &roots)
			}
		}
		out.Write(roots.Bytes())
	}
	c.block(s.Body.List, out, depth+1, nil)
	emit(depth, "}")
	emit(depth-1, "}")
	return true
}

// Keep a hidden typed cursor, advanced before the body. continue (including
// labeled continue from a nested loop) cannot skip its step, body assignments
// do not change the cursor, and even a maximum unsigned bound cannot overflow.
func (c *converter) nativeIntegerRange(s *ast.RangeStmt, label *ast.Ident, out io.Writer, depth int) bool {
	if s.Value != nil || s.Key != nil && (ident(s.Key) == nil || s.Tok != token.DEFINE && s.Tok != token.ASSIGN) {
		c.fail(s, "integer range requires one identifier binding or no binding")
		return true
	}
	t := types.Default(c.info.TypeOf(s.X))
	typ := c.typename(t, s.X)
	writeLine(out, depth, "{")
	depth++
	bound := c.fresh("go_integer_limit_")
	cursor := c.fresh("go_integer_cursor_")
	writeLine(out, depth, bound+": "+typ+" = "+c.exprAs(s.X, t))
	writeLine(out, depth, cursor+": "+typ+" = 0")
	condition := cursor + " < " + bound
	if label != nil {
		name := c.fresh("go_integer_more_")
		c.bindLoop(label, name)
		defer delete(c.labels, c.object(label))
		condition = name + " := " + condition
	}
	writeLine(out, depth, "while "+condition+" {")
	current := c.fresh("go_integer_value_")
	writeLine(out, depth+1, current+" := "+cursor)
	writeLine(out, depth+1, cursor+" += 1")
	if id := ident(s.Key); id != nil && id.Name != "_" {
		obj := c.object(id)
		value := "cast(" + c.typename(obj.Type(), id) + ")(" + current + ")"
		if s.Tok != token.DEFINE || !c.managedHeapBind(obj, value, out, depth+1) {
			op := " = "
			if s.Tok == token.DEFINE {
				op = " := "
			}
			writeLine(out, depth+1, c.expr(id)+op+value)
		}
		c.managedBinding(obj, out)
	}
	c.block(s.Body.List, out, depth+1, nil)
	writeLine(out, depth, "}")
	writeLine(out, depth-1, "}")
	return true
}
