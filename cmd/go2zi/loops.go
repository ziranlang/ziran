package main

import (
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"maps"
	"strings"
)

type checkedRange struct {
	cursor, last *ast.Ident
}

func (c *converter) enterLoop(r *checkedRange) func() {
	previous := c.loopRange
	previousSwitch := c.nativeSwitch
	c.loopRange = r
	c.nativeSwitch = nil
	return func() {
		c.loopRange = previous
		c.nativeSwitch = previousSwitch
	}
}

func (c *converter) bindLoop(label *ast.Ident, name string) {
	if label == nil {
		return
	}
	if c.labels == nil {
		c.labels = make(map[types.Object]string)
	}
	c.labels[c.object(label)] = name
}

func (c *converter) labeledLoop(s *ast.LabeledStmt, out io.Writer, depth int) bool {
	defer c.enterLoop(nil)()
	switch loop := s.Stmt.(type) {
	case *ast.ForStmt:
		if c.namedWhile(loop, s.Label, out, depth) {
			return true
		}
		init, ok := loop.Init.(*ast.AssignStmt)
		if !ok || len(init.Lhs) != 1 {
			return false
		}
		counter := ident(init.Lhs[0])
		if counter == nil {
			return false
		}
		item := counter
		// Collection loops name their value binding, rather than the
		// generated cursor used to traverse their backing storage.
		if condition, ok := loop.Cond.(*ast.BinaryExpr); ok && condition.Op == token.LSS && len(loop.Body.List) > 0 {
			if def, ok := loop.Body.List[0].(*ast.AssignStmt); ok && len(def.Lhs) == 1 {
				if value := ident(def.Lhs[0]); value != nil {
					item = value
				}
			}
		}
		c.bindLoop(s.Label, c.expr(item))
		if c.numericLoop(loop, out, depth, c.loopPrefix(loop.For)) {
			return true
		}
		delete(c.labels, c.object(s.Label))
	case *ast.RangeStmt:
		if value := ident(loop.Value); value != nil && value.Name != "_" {
			c.bindLoop(s.Label, c.expr(value))
			c.rangeStatement(loop, out, depth)
			return true
		}
	}
	return false
}

// A named while condition remains a scoped bool in Go, followed by its exit
// guard. Reconstruct the binding so both its reads and labeled exits survive.
func (c *converter) namedWhile(loop *ast.ForStmt, label *ast.Ident, out io.Writer, depth int) bool {
	if loop.Init != nil || loop.Post != nil || len(loop.Body.List) < 2 {
		return false
	}
	truth := ident(loop.Cond)
	if truth == nil || c.object(truth) != types.Universe.Lookup("true") {
		return false
	}
	previous := maps.Clone(c.bindings)
	matched := false
	defer func() {
		if !matched {
			c.bindings = previous
		}
	}()
	body := loop.Body.List
	for i := 0; i+1 < len(body); i++ {
		if i+2 < len(body) && c.shortCircuitTemporary(body[i], body[i+1], body[i+2]) {
			i++
			continue
		}
		if c.inlineValueTemporary(body[i], body[i+1]) {
			continue
		}
		def, ok := body[i].(*ast.AssignStmt)
		if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 {
			return false
		}
		name := ident(def.Lhs[0])
		if name == nil || !types.Identical(c.object(name).Type(), types.Typ[types.Bool]) {
			return false
		}
		guard, ok := body[i+1].(*ast.IfStmt)
		if !ok || guard.Init != nil || guard.Else != nil || len(guard.Body.List) != 1 {
			return false
		}
		negation, ok := ast.Unparen(guard.Cond).(*ast.UnaryExpr)
		if !ok || negation.Op != token.NOT || !sameExpr(c, negation.X, name) {
			return false
		}
		exit, ok := guard.Body.List[0].(*ast.BranchStmt)
		if !ok || exit.Tok != token.BREAK || exit.Label != nil {
			return false
		}
		binding := c.expr(name)
		c.bindLoop(label, binding)
		writeLine(out, depth, "while "+binding+" := "+c.expr(def.Rhs[0])+" {")
		c.block(body[i+2:], out, depth+1, nil)
		writeLine(out, depth, "}")
		matched = true
		return true
	}
	return false
}

func rangeDefinition(stmt ast.Stmt) (*ast.Ident, ast.Expr) {
	switch def := stmt.(type) {
	case *ast.AssignStmt:
		if def.Tok == token.DEFINE && len(def.Lhs) == 1 && len(def.Rhs) == 1 {
			return ident(def.Lhs[0]), def.Rhs[0]
		}
	case *ast.DeclStmt:
		if group, ok := def.Decl.(*ast.GenDecl); ok && group.Tok == token.VAR && len(group.Specs) == 1 {
			if value, ok := group.Specs[0].(*ast.ValueSpec); ok && len(value.Names) == 1 && len(value.Values) == 1 {
				return value.Names[0], value.Values[0]
			}
		}
	}
	return nil, nil
}

// A collection over an array view captures its storage once, then keeps a
// bounded view, count and cursor. Recover the whole checked loop: removing
// only its outer slice would lose the snapshot emitted for the loop operand.
func (c *converter) capturedCollection(block *ast.BlockStmt, out io.Writer, depth int) bool {
	if len(block.List) != 5 {
		return false
	}
	storage, operand := rangeDefinition(block.List[0])
	view, bounds := rangeDefinition(block.List[1])
	count, length := rangeDefinition(block.List[2])
	cursor, initial := rangeDefinition(block.List[3])
	if storage == nil || view == nil || count == nil || cursor == nil ||
		!strings.HasPrefix(storage.Name, "value_") || !strings.HasPrefix(view.Name, "loop_view_") {
		return false
	}
	suffix := strings.TrimPrefix(view.Name, "loop_view_")
	if count.Name != "loop_count_"+suffix || cursor.Name != "loop_cursor_"+suffix ||
		c.uses[c.object(storage)] != 3 || c.uses[c.object(view)] != 2 ||
		c.uses[c.object(count)] != 1 || c.uses[c.object(cursor)] != 3 {
		return false
	}
	outer, ok := ast.Unparen(operand).(*ast.SliceExpr)
	if !ok || outer.Slice3 || outer.Low != nil || outer.High != nil {
		return false
	}
	arrayView, ok := ast.Unparen(outer.X).(*ast.SliceExpr)
	if !ok {
		return false
	}
	if arrayView.Slice3 {
		array, ok := c.info.TypeOf(arrayView.X).Underlying().(*types.Array)
		low, lowOK := intValue(c, arrayView.Low)
		high, highOK := intValue(c, arrayView.High)
		max, maxOK := intValue(c, arrayView.Max)
		if !ok || !lowOK || !highOK || !maxOK || low != 0 || high != array.Len() || max != high {
			return false
		}
	} else {
		owner := c.vectorData(arrayView.X)
		high, ok := arrayView.High.(*ast.SelectorExpr)
		low, lowOK := intValue(c, arrayView.Low)
		if owner == nil || !ok || high.Sel.Name != "Count" || !sameExpr(c, high.X, owner) || !lowOK || low != 0 {
			return false
		}
	}
	bounded, ok := ast.Unparen(bounds).(*ast.SliceExpr)
	if !ok || !bounded.Slice3 || !sameExpr(c, bounded.X, storage) ||
		!sameExpr(c, bounded.High, bounded.Max) || !c.collectionBound(storage, bounded.High) {
		return false
	}
	zero, zeroOK := intValue(c, bounded.Low)
	start, startOK := intValue(c, initial)
	if !zeroOK || zero != 0 || !startOK || start != 0 || !c.collectionBound(view, length) {
		return false
	}
	loop, ok := block.List[4].(*ast.ForStmt)
	if !ok || loop.Init != nil || loop.Post != nil || len(loop.Body.List) < 3 {
		return false
	}
	condition, ok := ast.Unparen(loop.Cond).(*ast.BinaryExpr)
	if !ok || condition.Op != token.LSS || !sameExpr(c, condition.X, cursor) || !sameExpr(c, condition.Y, count) {
		return false
	}
	body := loop.Body.List
	index, indexValue := rangeDefinition(body[0])
	item, itemValue := rangeDefinition(body[1])
	if index == nil || index.Name != "loop_index_"+suffix || c.uses[c.object(index)] != 1 ||
		!sameExpr(c, indexValue, cursor) || item == nil || !c.rangeStep(body[len(body)-1], cursor) {
		return false
	}
	access, ok := ast.Unparen(itemValue).(*ast.IndexExpr)
	if !ok || !sameExpr(c, access.X, view) || !sameExpr(c, access.Index, index) {
		return false
	}
	defer c.enterLoop(nil)()
	writeLine(out, depth, c.loopPrefix(loop.For)+"for "+c.expr(item)+": "+c.expr(arrayView)+" {")
	c.block(body[2:len(body)-1], out, depth+1, nil)
	writeLine(out, depth, "}")
	return true
}

func (c *converter) rangeExit(stmt ast.Stmt, r checkedRange, label *ast.Ident) bool {
	guard, ok := stmt.(*ast.IfStmt)
	if !ok || guard.Init != nil || guard.Else != nil || len(guard.Body.List) != 1 {
		return false
	}
	condition, ok := ast.Unparen(guard.Cond).(*ast.BinaryExpr)
	if !ok || condition.Op != token.EQL || !sameExpr(c, condition.X, r.cursor) || !sameExpr(c, condition.Y, r.last) {
		return false
	}
	branch, ok := guard.Body.List[0].(*ast.BranchStmt)
	return ok && branch.Tok == token.BREAK && (branch.Label == nil && label == nil ||
		branch.Label != nil && label != nil && c.object(branch.Label) == c.object(label))
}

func (c *converter) rangeStep(stmt ast.Stmt, cursor *ast.Ident) bool {
	step, ok := stmt.(*ast.IncDecStmt)
	return ok && step.Tok == token.INC && sameExpr(c, step.X, cursor)
}

// The exporter captures computed inclusive bounds once and guards the final
// increment against overflow. A labeled continue carries the same guard/step.
func (c *converter) capturedNamedRange(block *ast.BlockStmt, out io.Writer, depth int) bool {
	if len(block.List) != 4 && len(block.List) != 5 {
		return false
	}
	first, low := rangeDefinition(block.List[0])
	last, high := rangeDefinition(block.List[1])
	cursor, initial := rangeDefinition(block.List[2])
	if first == nil || last == nil || cursor == nil || !strings.HasPrefix(first.Name, "range_first_") ||
		!strings.HasPrefix(last.Name, "range_last_") || strings.TrimPrefix(first.Name, "range_first_") != strings.TrimPrefix(last.Name, "range_last_") ||
		strings.HasPrefix(cursor.Name, "range_cursor_") || !sameExpr(c, initial, first) || c.uses[c.object(first)] != 1 {
		return false
	}
	loopIndex := 3
	if len(block.List) == 5 {
		guard, ok := block.List[3].(*ast.AssignStmt)
		if !ok || guard.Tok != token.ASSIGN || len(guard.Lhs) != 1 || len(guard.Rhs) != 1 ||
			ident(guard.Lhs[0]) == nil || ident(guard.Lhs[0]).Name != "_" || !sameExpr(c, guard.Rhs[0], cursor) {
			return false
		}
		loopIndex++
	}
	statement := block.List[loopIndex]
	var label *ast.Ident
	if labeled, ok := statement.(*ast.LabeledStmt); ok {
		label = labeled.Label
		statement = labeled.Stmt
	}
	loop, ok := statement.(*ast.ForStmt)
	if !ok || loop.Init != nil || loop.Post != nil || len(loop.Body.List) < 2 {
		return false
	}
	condition, ok := ast.Unparen(loop.Cond).(*ast.BinaryExpr)
	if !ok || condition.Op != token.LEQ || !sameExpr(c, condition.X, cursor) || !sameExpr(c, condition.Y, last) {
		return false
	}
	body := loop.Body.List
	r := checkedRange{cursor, last}
	end := len(body) - 2
	if !c.rangeExit(body[len(body)-2], r, nil) || !c.rangeStep(body[len(body)-1], cursor) {
		// An unconditional continue terminates the emitted sequence, leaving
		// its guard/step in place of the otherwise unreachable loop footer.
		if len(body) < 3 {
			return false
		}
		branch, ok := body[len(body)-1].(*ast.BranchStmt)
		if !ok || branch.Tok != token.CONTINUE ||
			branch.Label != nil && (label == nil || c.object(branch.Label) != c.object(label)) ||
			!c.rangeExit(body[len(body)-3], r, branch.Label) || !c.rangeStep(body[len(body)-2], cursor) {
			return false
		}
		end = len(body)
	}
	defer c.enterLoop(&r)()
	name := c.expr(cursor)
	c.bindLoop(label, name)
	if label != nil {
		if c.ranges == nil {
			c.ranges = make(map[types.Object]checkedRange)
		}
		c.ranges[c.object(label)] = r
	}
	lowText := c.expr(low)
	// Go's typed bound declarations supply context to otherwise bare
	// constants. A Ziran range infers that context from its bound expressions.
	if c.info.Types[low].Value != nil {
		lowText = "cast(" + c.typename(c.object(cursor).Type(), low) + ")(" + lowText + ")"
	}
	writeLine(out, depth, c.loopPrefix(loop.For)+"for "+name+": "+lowText+".."+c.expr(high)+" {")
	c.block(body[:end], out, depth+1, nil)
	writeLine(out, depth, "}")
	return true
}

func (c *converter) rangeContinue(stmts []ast.Stmt, out io.Writer, depth int) int {
	if len(stmts) < 3 {
		return 0
	}
	branch, ok := stmts[2].(*ast.BranchStmt)
	if !ok || branch.Tok != token.CONTINUE {
		return 0
	}
	var r checkedRange
	name := ""
	if branch.Label != nil {
		obj := c.object(branch.Label)
		r, ok = c.ranges[obj]
		if !ok {
			return 0
		}
		name = " " + c.labels[obj]
	} else if c.loopRange != nil {
		r = *c.loopRange
	} else {
		return 0
	}
	if !c.rangeExit(stmts[0], r, branch.Label) || !c.rangeStep(stmts[1], r.cursor) {
		return 0
	}
	writeLine(out, depth, "continue"+name+";")
	return 3
}
