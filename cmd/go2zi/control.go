package main

import (
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"maps"
	"slices"
	"strings"
)

// Recover a conditional's staged condition and complete result together.
func (c *converter) conditionalConditionTemporary(stmts []ast.Stmt) int {
	if len(stmts) < 4 {
		return 0
	}
	value, exp := generatedValue(stmts[0])
	branch, ok := stmts[2].(*ast.IfStmt)
	if value == nil || !ok || c.uses[c.object(value)] != 1 || c.object(value).Type() != types.Typ[types.Bool] || !sameExpr(c, branch.Cond, value) {
		return 0
	}
	previous := maps.Clone(c.bindings)
	c.bindings[c.object(value)] = binding{name: c.exprAs(exp, types.Typ[types.Bool])}
	if !c.conditionalTemporary(stmts[1], stmts[2], stmts[3]) {
		c.bindings = previous
		return 0
	}
	return 3
}

// Recover boolean staging without moving the right operand out of its branch.
// Object identity and use counts exclude mutable user variables.
func (c *converter) shortCircuitTemporary(first, second, next ast.Stmt) bool {
	value, initial := generatedValue(first)
	if value == nil {
		return false
	}
	obj := c.object(value)
	if c.uses[obj] != 3 || !types.Identical(obj.Type(), types.Typ[types.Bool]) || !c.firstStatementRead(obj, next) {
		return false
	}
	branch, ok := second.(*ast.IfStmt)
	if !ok || branch.Init != nil || branch.Else != nil {
		return false
	}
	condition := ast.Unparen(branch.Cond)
	op := " && "
	if negation, ok := condition.(*ast.UnaryExpr); ok && negation.Op == token.NOT {
		op = " || "
		condition = ast.Unparen(negation.X)
	}
	if id := ident(condition); id == nil || c.object(id) != obj {
		return false
	}
	body := branch.Body.List
	if len(body) < 1 {
		return false
	}
	assign, ok := body[len(body)-1].(*ast.AssignStmt)
	if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
		return false
	}
	if id := ident(assign.Lhs[0]); id == nil || c.object(id) != obj {
		return false
	}
	rhs := assign.Rhs[0]
	previous := maps.Clone(c.bindings)
	previousViews := maps.Clone(c.emptyViews)
	previousTextViews := maps.Clone(c.textViews)
	var compact []ast.Stmt
	for i := 0; i < len(body); i++ {
		if count := c.pointerIndexTemporaries(body[i:]); count > 0 {
			i += count - 1
			continue
		}
		compact = append(compact, body[i])
	}
	body = compact
	for i := 0; i+1 < len(body); i++ {
		if count := c.textViewTemporaries(body[i:]); count > 0 {
			i += count - 1
			continue
		}
		if count := c.vectorLookup(body[i:]); count > 0 {
			i += count - 1
			continue
		}
		if count := c.builderTemporary(body[i:]); count > 0 {
			i += count - 1
			continue
		}
		if count := c.vectorReserveTemporary(body[i:]); count > 0 {
			i += count - 1
			continue
		}
		if count := c.vectorTemporary(body[i:]); count > 0 {
			i += count - 1
			continue
		}
		if c.emptySliceTemporary(body[i], body[i+1:]...) {
			continue
		}
		if count := c.inlineExpressionTemporaries(body[i:]); count > 0 {
			i += count - 1
			continue
		}
		if !c.inlineValueTemporary(body[i], body[i+1]) {
			c.bindings = previous
			c.emptyViews = previousViews
			c.textViews = previousTextViews
			return false
		}
	}
	left, right := c.exprAs(initial, obj.Type()), c.exprAs(rhs, obj.Type())
	c.bindings[obj] = binding{name: "(" + left + op + right + ")"}
	return true
}

// A condition with staged calls is emitted as an unconditional Go loop whose
// first operation exits when the condition is false. Restore that condition
// before translating the body, so it is evaluated on every iteration.
func (c *converter) loopCondition(body []ast.Stmt) (string, int) {
	previous := maps.Clone(c.bindings)
	matched := false
	defer func() {
		if !matched {
			c.bindings = previous
		}
	}()
	for i := 0; i < len(body); i++ {
		if guard, ok := body[i].(*ast.IfStmt); ok && guard.Init == nil && guard.Else == nil && len(guard.Body.List) == 1 {
			negation, ok := ast.Unparen(guard.Cond).(*ast.UnaryExpr)
			branch, exits := guard.Body.List[0].(*ast.BranchStmt)
			if ok && negation.Op == token.NOT && exits && branch.Tok == token.BREAK && branch.Label == nil {
				matched = true
				return c.expr(negation.X), i + 1
			}
		}
		if i+2 < len(body) && c.shortCircuitTemporary(body[i], body[i+1], body[i+2]) {
			i++
			continue
		}
		if i+1 < len(body) && c.inlineValueTemporary(body[i], body[i+1]) {
			continue
		}
		return "", 0
	}
	return "", 0
}

func (c *converter) firstStatementRead(obj types.Object, stmt ast.Stmt) bool {
	var next ast.Expr
	switch s := stmt.(type) {
	case *ast.ReturnStmt:
		if len(s.Results) == 1 {
			next = s.Results[0]
		}
	case *ast.IfStmt:
		if s.Init == nil {
			next = s.Cond
		}
	case *ast.DeclStmt:
		if group, ok := s.Decl.(*ast.GenDecl); ok && group.Tok == token.VAR && len(group.Specs) == 1 {
			if value, ok := group.Specs[0].(*ast.ValueSpec); ok && len(value.Names) == 1 && len(value.Values) == 1 {
				next = value.Values[0]
			}
		}
	case *ast.AssignStmt:
		if len(s.Lhs) == 1 && len(s.Rhs) == 1 && ident(s.Lhs[0]) != nil {
			next = s.Rhs[0]
		}
	case *ast.ExprStmt:
		next = s.X
	}
	return c.firstRead(obj, next)
}

func (c *converter) firstRead(obj types.Object, exp ast.Expr) bool {
	if exp == nil {
		return false
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident:
		return c.object(e) == obj
	case *ast.UnaryExpr:
		if e.Op == token.AND {
			addressed := ast.Unparen(e.X)
			for {
				switch place := addressed.(type) {
				case *ast.StarExpr:
					return c.firstRead(obj, place.X)
				case *ast.SelectorExpr:
					typ := c.info.TypeOf(place.X)
					if typ == nil {
						return false
					}
					if _, pointer := typ.Underlying().(*types.Pointer); pointer {
						return c.firstRead(obj, place.X)
					}
					addressed = ast.Unparen(place.X)
				case *ast.IndexExpr:
					switch c.info.TypeOf(place.X).Underlying().(type) {
					case *types.Pointer, *types.Slice:
						return c.firstRead(obj, place.X)
					}
					addressed = ast.Unparen(place.X)
				default:
					return false
				}
			}
		}
		return c.firstRead(obj, e.X)
	case *ast.StarExpr:
		if pointer, _ := c.pointerOffset(e); pointer != nil {
			return c.firstRead(obj, pointer)
		}
		return c.firstRead(obj, e.X)
	case *ast.SelectorExpr:
		return c.firstRead(obj, e.X)
	case *ast.IndexExpr:
		if pointer, _ := c.pointerIndex(e); pointer != nil {
			return c.firstRead(obj, pointer)
		}
		return c.firstRead(obj, e.X)
	case *ast.SliceExpr:
		return c.firstRead(obj, e.X)
	case *ast.BinaryExpr:
		return c.firstRead(obj, e.X) || e.Op != token.LAND && e.Op != token.LOR && c.stableScalarRead(e.X) && c.firstRead(obj, e.Y)
	case *ast.CompositeLit:
		if len(e.Elts) > 0 {
			first := e.Elts[0]
			if field, ok := first.(*ast.KeyValueExpr); ok {
				first = field.Value
			}
			return c.firstRead(obj, first)
		}
	case *ast.CallExpr:
		if c.info.Types[e.Fun].IsType() && len(e.Args) == 1 {
			return c.firstRead(obj, e.Args[0])
		}
		if fn := ident(e.Fun); fn != nil && len(e.Args) == 1 && (c.object(fn) == types.Universe.Lookup("len") || c.object(fn) == types.Universe.Lookup("cap")) {
			return c.firstRead(obj, e.Args[0])
		}
		// A declared function's callee evaluation reads nothing.
		if len(e.Args) > 0 && !e.Ellipsis.IsValid() && c.staticCall(e) {
			return c.firstRead(obj, e.Args[0])
		}
		return c.firstRead(obj, e.Fun)
	}
	return false
}

// An unaliased scalar local cannot change during a called procedure. Reads of
// globals, pointers, record fields and operations that may panic stay ordered.
func (c *converter) stableScalarRead(exp ast.Expr) bool {
	if c.info.Types[exp].Value != nil {
		return true
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident:
		obj, ok := c.object(e).(*types.Var)
		if !ok || obj.IsField() || obj.Parent() == nil || c.packageObject(obj) {
			return false
		}
		basic, ok := obj.Type().Underlying().(*types.Basic)
		if !ok || basic.Info()&(types.IsNumeric|types.IsBoolean|types.IsString) == 0 {
			return false
		}
		stable := true
		for _, file := range c.files {
			ast.Inspect(file, func(n ast.Node) bool {
				if address, ok := n.(*ast.UnaryExpr); ok && address.Op == token.AND && sameExpr(c, address.X, e) {
					stable = false
				}
				if closure, ok := n.(*ast.FuncLit); ok {
					ast.Inspect(closure, func(inner ast.Node) bool {
						if id, ok := inner.(*ast.Ident); ok && c.object(id) == obj {
							stable = false
						}
						return stable
					})
				}
				return stable
			})
			if !stable {
				break
			}
		}
		return stable
	case *ast.UnaryExpr:
		return (e.Op == token.ADD || e.Op == token.SUB || e.Op == token.NOT || e.Op == token.XOR) && c.stableScalarRead(e.X)
	case *ast.BinaryExpr:
		return e.Op != token.QUO && e.Op != token.REM && e.Op != token.SHL && e.Op != token.SHR && c.stableScalarRead(e.X) && c.stableScalarRead(e.Y)
	}
	return false
}

func (c *converter) argumentRead(obj types.Object, stmt ast.Stmt) bool {
	call := statementCall(stmt)
	if call == nil {
		return false
	}
	_, function := c.callTarget(call).(*types.Func)
	pkg, _ := c.symbol(call.Fun)
	if !function && pkg == "" {
		return false
	}
	for _, arg := range call.Args {
		if c.firstRead(obj, arg) {
			return true
		}
		if !c.effectFree(arg) {
			return false
		}
	}
	return false
}

// A staged call may cross constants and unaliased scalar local reads. Those
// reads cannot change during the call; receivers and checked operations must
// keep their original evaluation order.
func (c *converter) constantArgumentRead(obj types.Object, stmt ast.Stmt) bool {
	call := statementCall(stmt)
	if call == nil {
		return false
	}
	if !c.staticCall(call) {
		return false
	}
	for _, arg := range call.Args {
		if c.firstRead(obj, arg) {
			return true
		}
		if !c.stableScalarRead(arg) {
			return false
		}
	}
	return false
}

func statementCall(stmt ast.Stmt) *ast.CallExpr {
	var expression ast.Expr
	switch s := stmt.(type) {
	case *ast.ExprStmt:
		expression = s.X
	case *ast.ReturnStmt:
		if len(s.Results) == 1 {
			expression = s.Results[0]
		}
	case *ast.AssignStmt:
		if len(s.Lhs) == 1 && len(s.Rhs) == 1 && ident(s.Lhs[0]) != nil && (s.Tok == token.ASSIGN || s.Tok == token.DEFINE) {
			expression = s.Rhs[0]
		}
	case *ast.DeclStmt:
		_, expression = generatedValue(s)
	}
	call, _ := ast.Unparen(expression).(*ast.CallExpr)
	return call
}

func (c *converter) staticCall(call *ast.CallExpr) bool {
	var target types.Object
	switch fun := ast.Unparen(call.Fun).(type) {
	case *ast.Ident:
		target = c.object(fun)
	case *ast.SelectorExpr:
		if c.info.Selections[fun] != nil {
			return false
		}
		target = c.object(fun.Sel)
	}
	_, ok := target.(*types.Func)
	return ok
}

// Restore consecutive captures only when they occupy the leading argument
// evaluations in exactly the captured order. Numeric Go conversions cannot
// panic; other argument operations must remain after all staged calls.
func (c *converter) inlineArgumentTemporaries(stmts []ast.Stmt) int {
	var values []*ast.Ident
	var initial []ast.Expr
	for _, stmt := range stmts {
		value, expression := generatedValue(stmt)
		if value == nil || c.uses[c.object(value)] != 1 {
			break
		}
		if _, array := c.object(value).Type().Underlying().(*types.Array); array && c.simdResult(expression) == "" {
			break
		}
		values = append(values, value)
		initial = append(initial, expression)
	}
	if len(values) < 2 || len(values) == len(stmts) {
		return 0
	}
	call := statementCall(stmts[len(values)])
	if call == nil || !c.staticCall(call) {
		return 0
	}
	next := 0
	for _, arg := range call.Args {
		if c.info.Types[arg].Value != nil {
			continue
		}
		for {
			cast, ok := ast.Unparen(arg).(*ast.CallExpr)
			if !ok || len(cast.Args) != 1 || !c.info.Types[cast.Fun].IsType() {
				break
			}
			scalar, basic := c.info.TypeOf(cast).Underlying().(*types.Basic)
			if !basic || scalar.Info()&types.IsNumeric == 0 {
				break
			}
			arg = cast.Args[0]
		}
		if !sameExpr(c, arg, values[next]) {
			// The exporter leaves unstaged only reads no staged call can change.
			if next > 0 && c.unstagedArgument(arg) {
				continue
			}
			return 0
		}
		next++
		if next == len(values) {
			for i, value := range values {
				c.bindings[c.object(value)] = binding{name: c.exprAs(initial[i], c.object(value).Type())}
			}
			return len(values)
		}
	}
	return 0
}

// Restore dependent scalar captures only when substitution keeps the same
// ordered reads, calls and possible panics. In particular, an array variable's
// address is stable while a slice descriptor or pointer receiver must be read
// before evaluating its index. Branch markers prevent moving an unconditional
// capture into a short-circuit operand.
func (c *converter) inlineExpressionTemporaries(stmts []ast.Stmt) int {
	var values []*ast.Ident
	initial := make(map[types.Object]ast.Expr)
	for _, stmt := range stmts {
		value, exp := generatedValue(stmt)
		if value == nil {
			value, exp = variableSnapshot(stmt)
		}
		if value == nil || c.uses[c.object(value)] < 1 {
			break
		}
		if _, array := c.object(value).Type().Underlying().(*types.Array); array && c.simdResult(exp) == "" {
			break
		}
		values = append(values, value)
		initial[c.object(value)] = exp
	}
	// A later generated declaration can itself consume the leading captures.
	for count := len(values); count >= 2; count-- {
		if count == len(stmts) {
			continue
		}
		result := statementExpression(stmts[count])
		if result == nil || !c.sameCaptureOrder(values[:count], initial, nil, result) {
			continue
		}
		for _, value := range values[:count] {
			obj := c.object(value)
			c.bindings[obj] = binding{name: c.exprAs(initial[obj], obj.Type())}
		}
		return count
	}
	return 0
}

// Compare evaluation traces before publishing substitutions. TextView emits
// its descriptor capture in the expression's prelude while the unsafe string
// construction stays in the final expression. Calls and branch boundaries
// constrain both phases. textViewObject validates the two descriptor reads.
func (c *converter) sameCaptureOrder(values []*ast.Ident, initial, views map[types.Object]ast.Expr, result ast.Expr) bool {
	active := make(map[types.Object]ast.Expr)
	for _, value := range values {
		active[c.object(value)] = initial[c.object(value)]
	}
	// Every reference must belong to this complete expression and its
	// dependent captures. A stable read can still be needed by a later
	// statement after that local binding has been assigned again.
	uses := make(map[types.Object]int)
	count := func(exp ast.Expr) {
		ast.Inspect(exp, func(n ast.Node) bool {
			if id, ok := n.(*ast.Ident); ok && active[c.info.Uses[id]] != nil {
				uses[c.info.Uses[id]]++
			}
			return true
		})
	}
	for _, value := range values {
		count(initial[c.object(value)])
	}
	count(result)
	for obj := range active {
		if uses[obj] != c.uses[obj] {
			return false
		}
	}
	type event struct {
		node ast.Node
		end  bool
	}
	trace := func(expand bool) ([]event, bool) {
		var events, staged []event
		prelude := false
		emit := func(value event) {
			if views != nil && prelude {
				staged = append(staged, value)
			} else {
				events = append(events, value)
			}
		}
		barrier := func(value event) {
			emit(value)
			if views != nil && !prelude {
				staged = append(staged, value)
			}
		}
		var visit, address func(ast.Expr) bool
		address = func(exp ast.Expr) bool {
			switch e := ast.Unparen(exp).(type) {
			case *ast.Ident:
				return active[c.object(e)] == nil && c.localAddress(e)
			case *ast.StarExpr:
				if !visit(e.X) {
					return false
				}
				emit(event{node: e})
			case *ast.SelectorExpr:
				selection := c.info.Selections[e]
				if selection == nil || selection.Kind() != types.FieldVal {
					return false
				}
				if !selection.Indirect() {
					return address(e.X)
				}
				if !visit(e.X) {
					return false
				}
				emit(event{node: e})
			case *ast.IndexExpr:
				if _, array := c.info.TypeOf(e.X).Underlying().(*types.Array); array {
					if !address(e.X) {
						return false
					}
				} else if !visit(e.X) {
					return false
				}
				if !visit(e.Index) {
					return false
				}
				emit(event{node: e})
			default:
				return false
			}
			return true
		}
		visit = func(exp ast.Expr) bool {
			if c.info.Types[exp].Value != nil {
				return true
			}
			switch e := ast.Unparen(exp).(type) {
			case *ast.BasicLit:
				return true
			case *ast.Ident:
				obj := c.object(e)
				if replacement := active[obj]; replacement != nil {
					if !expand {
						return true
					}
					previous := prelude
					prelude = views != nil
					ok := visit(replacement)
					prelude = previous
					return ok
				}
				if _, variable := obj.(*types.Var); variable && !c.stableBindingRead(e) {
					emit(event{node: e})
				}
			case *ast.UnaryExpr:
				if e.Op == token.AND {
					return address(e.X)
				}
				if e.Op == token.ARROW || !visit(e.X) {
					return false
				}
			case *ast.BinaryExpr:
				if !visit(e.X) {
					return false
				}
				branch := e.Op == token.LAND || e.Op == token.LOR
				if branch {
					barrier(event{node: e})
				}
				if !visit(e.Y) {
					return false
				}
				if branch {
					barrier(event{node: e, end: true})
				} else if e.Op == token.QUO || e.Op == token.REM || e.Op == token.SHL || e.Op == token.SHR {
					emit(event{node: e, end: true})
				}
			case *ast.StarExpr:
				if pointer, subscript := c.pointerOffset(e); pointer != nil {
					if !visit(pointer) || !visit(subscript) {
						return false
					}
				} else if !visit(e.X) {
					return false
				}
				emit(event{node: e})
			case *ast.IndexExpr:
				arrayAddress := false
				if id := ident(e.X); id != nil {
					_, variable := c.object(id).(*types.Var)
					_, array := c.info.TypeOf(id).Underlying().(*types.Array)
					arrayAddress = variable && array
				}
				if !arrayAddress && !visit(e.X) || !visit(e.Index) {
					return false
				}
				emit(event{node: e})
			case *ast.SliceExpr:
				if !visit(e.X) || e.Low != nil && !visit(e.Low) || e.High != nil && !visit(e.High) || e.Max != nil && !visit(e.Max) {
					return false
				}
				emit(event{node: e})
			case *ast.SelectorExpr:
				if c.info.Selections[e] != nil {
					if !visit(e.X) {
						return false
					}
					emit(event{node: e})
				} else if _, variable := c.object(e.Sel).(*types.Var); variable {
					emit(event{node: e})
				}
			case *ast.CompositeLit:
				switch c.info.TypeOf(e).Underlying().(type) {
				case *types.Struct, *types.Array:
				default:
					return false
				}
				for _, element := range e.Elts {
					if field, ok := element.(*ast.KeyValueExpr); ok {
						element = field.Value
					}
					if !visit(element) {
						return false
					}
				}
				barrier(event{node: e})
			case *ast.CallExpr:
				if obj := c.textViewObject(e); obj != nil && views[obj] != nil && active[obj] != nil {
					if expand {
						previous := prelude
						prelude = true
						ok := visit(active[obj])
						prelude = previous
						if !ok {
							return false
						}
					}
					emit(event{node: e})
					return true
				}
				if e.Ellipsis.IsValid() || !c.info.Types[e.Fun].IsType() && !visit(e.Fun) {
					return false
				}
				for _, arg := range e.Args {
					if !visit(arg) {
						return false
					}
				}
				barrier(event{node: e})
			default:
				return false
			}
			return true
		}
		if !expand {
			prelude = views != nil
			for _, value := range values {
				if !visit(initial[c.object(value)]) {
					return nil, false
				}
			}
		}
		prelude = false
		ok := visit(result)
		return append(staged, events...), ok
	}
	before, ok := trace(false)
	if !ok {
		return false
	}
	after, ok := trace(true)
	return ok && slices.Equal(before, after)
}

// This permits checks which panic, but no writes, callbacks, channel receives,
// or arbitrary calls. It is used only to move an otherwise effectless read.
func (c *converter) effectFree(exp ast.Expr) bool {
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident, *ast.BasicLit:
		return true
	case *ast.UnaryExpr:
		return e.Op != token.ARROW && c.effectFree(e.X)
	case *ast.BinaryExpr:
		return c.effectFree(e.X) && c.effectFree(e.Y)
	case *ast.CallExpr:
		if fn := ident(e.Fun); fn != nil && len(e.Args) == 1 && (c.object(fn) == types.Universe.Lookup("len") || c.object(fn) == types.Universe.Lookup("cap")) {
			return c.effectFree(e.Args[0])
		}
		if !c.info.Types[e.Fun].IsType() {
			callee := c.callTarget(e)
			if callee == nil || !c.helpers[callee] || (callee.Name() != "floatToInt" && callee.Name() != "shiftCount") {
				return false
			}
		}
		for _, arg := range e.Args {
			if !c.effectFree(arg) {
				return false
			}
		}
		return true
	}
	return false
}

func (c *converter) conditionalTemporary(first, second, next ast.Stmt) bool {
	value, initial := generatedValue(first)
	if value == nil {
		return false
	}
	obj := c.object(value)
	zero := c.info.Types[initial].Value
	isZero := zero != nil && ((zero.Kind() == constant.Int || zero.Kind() == constant.Float) && constant.Sign(zero) == 0 || zero.Kind() == constant.String && constant.StringVal(zero) == "")
	if c.uses[obj] != 3 || !(isZero || c.zeroValue(initial, obj.Type())) || !c.firstStatementRead(obj, next) {
		return false
	}
	branch, ok := second.(*ast.IfStmt)
	if !ok || branch.Init != nil {
		return false
	}
	other, ok := branch.Else.(*ast.BlockStmt)
	if !ok {
		return false
	}
	// Check both branches before publishing any temporary substitutions.
	type capture struct {
		object types.Object
		value  ast.Expr
	}
	var captures []capture
	branchValue := func(body []ast.Stmt) ast.Expr {
		if len(body) < 1 || len(body) > 2 {
			return nil
		}
		assign, ok := body[len(body)-1].(*ast.AssignStmt)
		if !ok || assign.Tok != token.ASSIGN || len(assign.Lhs) != 1 || len(assign.Rhs) != 1 {
			return nil
		}
		if id := ident(assign.Lhs[0]); id == nil || c.object(id) != obj {
			return nil
		}
		if len(body) == 2 {
			id, exp := generatedValue(body[0])
			if id == nil || c.uses[c.object(id)] != 1 || !c.firstRead(c.object(id), assign.Rhs[0]) {
				return nil
			}
			captures = append(captures, capture{c.object(id), exp})
		}
		return assign.Rhs[0]
	}
	yes, no := branchValue(branch.Body.List), branchValue(other.List)
	if yes == nil || no == nil {
		return false
	}
	if basic, ok := obj.Type().(*types.Basic); ok && basic.Info()&types.IsInteger != 0 && basic.Kind() != types.Int64 {
		_, yesLiteral := ast.Unparen(yes).(*ast.BasicLit)
		_, noLiteral := ast.Unparen(no).(*ast.BasicLit)
		if yesLiteral || noLiteral {
			return false
		}
	}
	for _, capture := range captures {
		c.bindings[capture.object] = binding{name: c.exprAs(capture.value, capture.object.Type())}
	}
	condition := c.expr(branch.Cond)
	valueText := func(exp ast.Expr) string {
		// Returning or declaring an ifx supplies its checked result context. The
		// emitter casts its untyped constant arms to that context; explicit
		// source casts instead fold early and would change the exported Go.
		ret, returns := next.(*ast.ReturnStmt)
		contextual := returns && len(ret.Results) == 1 && types.Identical(c.resultType, obj.Type()) && sameExpr(c, ret.Results[0], value)
		if definition, ok := next.(*ast.AssignStmt); ok && definition.Tok == token.DEFINE || isDecl(next) {
			name, source := rangeDefinition(next)
			contextual = name != nil && types.Identical(c.object(name).Type(), obj.Type()) && sameExpr(c, source, value)
		}
		if contextual {
			call, converted := ast.Unparen(exp).(*ast.CallExpr)
			if converted && len(call.Args) == 1 && c.info.Types[call.Fun].IsType() && types.Identical(c.info.TypeOf(call), obj.Type()) {
				_, literal := ast.Unparen(call.Args[0]).(*ast.BasicLit)
				_, basic := obj.Type().(*types.Basic)
				if literal && basic && c.info.Types[call.Args[0]].Value != nil {
					return c.expr(call.Args[0])
				}
			}
		}
		return c.exprAs(exp, obj.Type())
	}
	a, b := valueText(yes), valueText(no)
	c.bindings[obj] = binding{name: "(ifx " + condition + " then " + a + " else " + b + ")"}
	return true
}

// The address of a local variable or of its direct fields reads no state.
func (c *converter) localAddress(exp ast.Expr) bool {
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident:
		obj, ok := c.object(e).(*types.Var)
		return ok && !obj.IsField() && obj.Parent() != nil && !c.packageObject(obj)
	case *ast.SelectorExpr:
		selection := c.info.Selections[e]
		return selection != nil && selection.Kind() == types.FieldVal && !selection.Indirect() && c.localAddress(e.X)
	}
	return false
}

func isDecl(stmt ast.Stmt) bool {
	_, declaration := stmt.(*ast.DeclStmt)
	return declaration
}

// The exporter snapshots a sliced or indexed variable before a later staged
// call with value_N := variable.
func variableSnapshot(stmt ast.Stmt) (*ast.Ident, ast.Expr) {
	def, ok := stmt.(*ast.AssignStmt)
	if !ok || def.Tok != token.DEFINE || len(def.Lhs) != 1 || len(def.Rhs) != 1 || ident(def.Rhs[0]) == nil {
		return nil, nil
	}
	value := ident(def.Lhs[0])
	if value == nil || !strings.HasPrefix(value.Name, "value_") {
		return nil, nil
	}
	return value, def.Rhs[0]
}

// An unaliased local, a direct field of one, a numeric conversion of either
// or the exporter's float formatting of one reads state no call can change.
func (c *converter) unstagedArgument(exp ast.Expr) bool {
	if c.stableScalarRead(exp) {
		return true
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.SelectorExpr:
		selection := c.info.Selections[e]
		if selection == nil || selection.Kind() != types.FieldVal || selection.Indirect() {
			return false
		}
		if id := ident(e.X); id != nil {
			return c.stableLocal(id)
		}
		return c.unstagedArgument(e.X)
	case *ast.CallExpr:
		if c.info.Types[e.Fun].IsType() {
			return len(e.Args) == 1 && c.unstagedArgument(e.Args[0])
		}
		if id := ident(e.Fun); id != nil && id.Name == "formatFloat" && c.skippedObject(c.object(id)) && len(e.Args) == 2 {
			return c.unstagedArgument(e.Args[0]) && c.info.Types[e.Args[1]].Value != nil
		}
	}
	return false
}

// A local variable whose address is never taken and that no closure uses.
func (c *converter) stableLocal(id *ast.Ident) bool {
	obj, ok := c.object(id).(*types.Var)
	if !ok || obj.IsField() || obj.Parent() == nil || c.packageObject(obj) {
		return false
	}
	if _, pointer := obj.Type().Underlying().(*types.Pointer); pointer {
		return false
	}
	stable := true
	for _, file := range c.files {
		ast.Inspect(file, func(n ast.Node) bool {
			if address, ok := n.(*ast.UnaryExpr); ok && address.Op == token.AND && storageRoot(address.X) != nil && sameExpr(c, storageRoot(address.X), id) {
				stable = false
			}
			if closure, ok := n.(*ast.FuncLit); ok {
				ast.Inspect(closure, func(inner ast.Node) bool {
					if use, ok := inner.(*ast.Ident); ok && c.object(use) == obj {
						stable = false
					}
					return stable
				})
			}
			return stable
		})
		if !stable {
			break
		}
	}
	return stable
}

// Only the local binding is stable. Reads through pointers, slices and other
// descriptors keep their trace events and possible panics. An address escape or
// closure capture excludes the binding; cache that proof for repeated traces.
func (c *converter) stableBindingRead(id *ast.Ident) bool {
	obj, ok := c.object(id).(*types.Var)
	if !ok || obj.IsField() || obj.Parent() == nil || c.packageObject(obj) {
		return false
	}
	switch types.Unalias(obj.Type()).(type) {
	case *types.Basic, *types.Pointer, *types.Slice, *types.Map, *types.Chan, *types.Signature, *types.Interface:
	default:
		// Arrays and records can expose storage through slices or implicit
		// pointer receivers. Named types may also have such receiver methods.
		return false
	}
	if stable, known := c.stableBindings[obj]; known {
		return stable
	}
	stable := true
	for _, file := range c.files {
		ast.Inspect(file, func(n ast.Node) bool {
			if address, ok := n.(*ast.UnaryExpr); ok && address.Op == token.AND && storageRoot(address.X) != nil && sameExpr(c, storageRoot(address.X), id) {
				stable = false
			}
			if closure, ok := n.(*ast.FuncLit); ok {
				ast.Inspect(closure, func(inner ast.Node) bool {
					if use, ok := inner.(*ast.Ident); ok && c.object(use) == obj {
						stable = false
					}
					return stable
				})
			}
			return stable
		})
		if !stable {
			break
		}
	}
	if c.stableBindings == nil {
		c.stableBindings = make(map[types.Object]bool)
	}
	c.stableBindings[obj] = stable
	return stable
}
