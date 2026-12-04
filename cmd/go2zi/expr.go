package main

import (
	"fmt"
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"strconv"
	"strings"
	"unicode/utf8"
)

func (c *converter) expr(exp ast.Expr) string {
	if data, ok := c.embedBytes[exp]; ok {
		return c.embeddedBytesValue(exp, data)
	}
	if exp != nil {
		if text, ok := c.managedJSONValue(exp); ok {
			return text
		}
	}
	if exp == nil {
		return ""
	}
	switch e := exp.(type) {
	case *ast.ParenExpr:
		if c.active.generated {
			if negative, ok := e.X.(*ast.UnaryExpr); ok && negative.Op == token.SUB && c.info.Types[negative].Value != nil {
				if basic, ok := c.info.TypeOf(e).(*types.Basic); ok && basic.Info()&types.IsUntyped == 0 {
					return "cast(" + c.typename(c.info.TypeOf(e), e) + ")(" + c.expr(negative) + ")"
				}
			}
			if subtraction, ok := e.X.(*ast.BinaryExpr); ok && subtraction.Op == token.SUB {
				if zero, ok := intValue(c, subtraction.X); ok && zero == 0 {
					if basic, ok := c.info.TypeOf(subtraction).Underlying().(*types.Basic); ok && basic.Info()&types.IsUnsigned != 0 {
						return "-(" + c.expr(subtraction.Y) + ")"
					}
				}
			}
		}
		return c.expr(e.X)
	case *ast.Ident:
		obj := c.object(e)
		if obj == types.Universe.Lookup("nil") {
			return "null"
		}
		if obj == types.Universe.Lookup("true") || obj == types.Universe.Lookup("false") {
			return e.Name
		}
		if e.Name == "_" {
			return c.fail(e, "blank identifier needs a discard statement")
		}
		if literal := c.tables[obj]; literal != nil {
			return c.literal(literal)
		}
		if fn, ok := obj.(*types.Func); ok && c.managed != nil && !c.active.generated && c.localPackage(fn.Pkg()) {
			return c.managedNamedFunction(fn, e)
		}
		if obj != nil {
			return c.ref(obj)
		}
	case *ast.BasicLit:
		if obj := c.folded[e]; obj != nil {
			return c.ref(obj)
		}
		value := c.info.Types[e].Value
		if value == nil {
			return c.fail(e, "cannot resolve literal")
		}
		if e.Kind == token.FLOAT {
			text := strings.ReplaceAll(e.Value, "_", "")
			if !strings.HasPrefix(text, "0x") && !strings.HasPrefix(text, "0X") {
				return text
			}
		}
		// Contextual typing can give an integer token a floating-point value.
		// Keep the integer spelling so the exporter retains default initializers
		// and explicit scalar literals exactly.
		if e.Kind == token.INT {
			if integer := constant.ToInt(value); integer.Kind() == constant.Int {
				return integer.ExactString()
			}
		}
		if value.Kind() == constant.String && !c.active.generated && !utf8.ValidString(constant.StringVal(value)) {
			return c.byteStringLiteral(constant.StringVal(value))
		}
		if text := constText(value); text != "" {
			return text
		}
	case *ast.BinaryExpr:
		if !c.active.generated && (e.Op == token.EQL || e.Op == token.NEQ) && nativeZeroStruct(c.info.TypeOf(e.X)) && nativeZeroStruct(c.info.TypeOf(e.Y)) {
			helper := c.fresh("GoEmptyStructEqual_")
			result := "true"
			if e.Op == token.NEQ {
				result = "false"
			}
			c.active.externs = append(c.active.externs, helper+" :: (left: [0]u8, right: [0]u8) -> bool {return "+result+"}\n")
			return helper + "(" + c.expr(e.X) + "," + c.expr(e.Y) + ")"
		}
		if text, ok := c.managedSliceNil(e); ok {
			return text
		}
		if c.managed != nil && (e.Op == token.EQL || e.Op == token.NEQ) {
			value := e.X
			if c.info.TypeOf(value) == types.Typ[types.UntypedNil] {
				value = e.Y
			}
			if _, ok := c.info.TypeOf(value).Underlying().(*types.Signature); ok {
				return "(" + c.expr(value) + ").code " + e.Op.String() + " null"
			}
		}
		if text, ok := c.managedEquality(e); ok {
			return text
		}
		left, right := c.binaryOperand(e.X, e.Op), c.binaryOperand(c.checkedShift(e), e.Op)
		if e.Op == token.AND_NOT {
			return "(" + left + " & ~(" + right + "))"
		}
		return "(" + left + " " + e.Op.String() + " " + right + ")"
	case *ast.UnaryExpr:
		if c.active.generated && e.Op == token.AND {
			if checked, ok := ast.Unparen(e.X).(*ast.StarExpr); ok {
				if id := ident(checked.X); id != nil && c.checkedAddresses[c.object(id)] {
					return c.expr(id)
				}
			}
		}
		if e.Op == token.AND && c.managed != nil && !c.active.generated {
			if literal, ok := ast.Unparen(e.X).(*ast.CompositeLit); ok && managedResultIndirect(c.info.TypeOf(literal)) {
				t := c.info.TypeOf(literal)
				if c.sizes.Sizeof(t) == 0 {
					return c.fail(e, "addressed Go aggregate needs a checked zero-size target layout")
				}
				value := c.managedRoot(c.expr(literal), t)
				return "cast(" + c.typename(c.info.TypeOf(e), e) + ")(" + c.managedResultStoredValue(t, value, e) + ")"
			}
		}
		if literal, ok := ast.Unparen(e.X).(*ast.BasicLit); ok && e.Op == token.SUB && literal.Kind == token.INT {
			return "-" + c.expr(literal)
		}
		op := e.Op.String()
		if e.Op == token.XOR {
			op = "~"
		}
		if e.Op == token.AND {
			op = "*"
		}
		if e.Op == token.ARROW {
			return c.fail(e, "channel receive has no checked typed lowering")
		}
		return op + "(" + c.expr(e.X) + ")"
	case *ast.StarExpr:
		if pointer, index := c.pointerOffset(e); pointer != nil {
			return "(" + c.expr(pointer) + ")[" + c.expr(index) + "]"
		}
		if obj, t, owner := c.unionAccess(e); obj != nil {
			return c.expr(owner) + "." + c.unionField(obj, t)
		}
		if !c.active.generated {
			return "(" + c.nativeCheckedPointer(c.exprAs(e.X, c.info.TypeOf(e.X)), c.info.TypeOf(e.X), e) + ").*"
		}
		return "(" + c.expr(e.X) + ").*"
	case *ast.IndexExpr:
		if !c.active.generated {
			if _, ok := c.info.TypeOf(e.X).Underlying().(*types.Slice); ok && c.managed != nil {
				return c.nativeSliceIndex(e)
			}
			if array, ok := c.info.TypeOf(e.X).Underlying().(*types.Array); ok {
				if index, constant := intValue(c, e.Index); constant && index >= 0 && index < array.Len() {
					return "(" + c.expr(e.X) + ")[" + c.expr(e.Index) + "]"
				}
				if star, ok := ast.Unparen(e.X).(*ast.StarExpr); ok {
					return c.nativeArrayIndex(c.exprAs(star.X, c.info.TypeOf(star.X)), c.expr(e.Index), c.info.TypeOf(star.X), c.info.TypeOf(e.Index), e)
				}
				return c.nativeArrayIndex(c.managedRoot("*("+c.expr(e.X)+")", types.NewPointer(c.info.TypeOf(e.X))), c.expr(e.Index), types.NewPointer(c.info.TypeOf(e.X)), c.info.TypeOf(e.Index), e)
			}
			if pointer, ok := c.info.TypeOf(e.X).Underlying().(*types.Pointer); ok {
				if _, array := pointer.Elem().Underlying().(*types.Array); array {
					return c.nativeArrayIndex(c.exprAs(e.X, c.info.TypeOf(e.X)), c.expr(e.Index), c.info.TypeOf(e.X), c.info.TypeOf(e.Index), e)
				}
			}
		}
		if pointer, index := c.pointerIndex(e); pointer != nil {
			return "(" + c.expr(pointer) + ")[" + c.expr(index) + "]"
		}
		if owner := c.vectorData(e.X); owner != nil {
			return c.expr(owner) + "[" + c.expr(e.Index) + "]"
		}
		if _, ok := c.info.TypeOf(e.X).Underlying().(*types.Map); ok {
			if !c.active.generated {
				return c.managedMapLookup(e, false)
			}
			if c.info.Types[e].HasOk() && c.info.Types[e].Type != nil {
				if _, multi := c.info.Types[e].Type.(*types.Tuple); multi {
					return c.fail(e, "a map lookup with comma-ok requires a checked result binding")
				}
			}
			c.active.stdlib["map_go"] = true
			return "MapGet(" + c.expr(e.X) + ", " + c.expr(e.Index) + ")"
		}
		return c.expr(e.X) + "[" + c.expr(e.Index) + "]"
	case *ast.SliceExpr:
		if c.active.generated {
			if pointer, ok := c.unsafeSliceView(e); ok {
				return "(" + c.expr(pointer) + ")[" + c.expr(e.Low) + ":" + c.expr(e.High) + "]"
			}
		}
		if c.managed != nil && !c.active.generated {
			if text, ok := c.nativeSliceExpression(e); ok {
				return text
			}
		}
		if owner := c.vectorData(e.X); owner != nil {
			if e.Slice3 {
				return c.fail(e, "owned vector views need their canonical two-index bounds")
			}
			low, high := c.expr(e.Low), c.expr(e.High)
			if n, ok := intValue(c, e.Low); ok && n == 0 {
				low = ""
			}
			if field, ok := ast.Unparen(e.High).(*ast.SelectorExpr); ok && field.Sel.Name == "Count" && sameExpr(c, field.X, owner) {
				high = ""
			}
			return c.expr(owner) + "[" + low + ":" + high + "]"
		}
		if id := ident(e.X); id != nil && c.emptyViews[c.object(id)] != "" && c.fullBoundedView(e) {
			return c.emptyViews[c.object(id)]
		}
		if !c.active.generated {
			_, isSlice := c.info.TypeOf(e.X).Underlying().(*types.Slice)
			if e.Slice3 && !sameExpr(c, e.High, e.Max) || isSlice && !e.Slice3 && !c.nativeSliceViewBounded(e) {
				return c.fail(e, "Go slice expression can expose capacity beyond its Ziran slice bound")
			}
		}
		if c.active.generated {
			if lit, ok := ast.Unparen(e.X).(*ast.BasicLit); ok && lit.Kind == token.STRING && e.Low == nil && !e.Slice3 {
				s, _ := strconv.Unquote(lit.Value)
				if limit, ok := intValue(c, e.High); ok && int64(len(s))-1 == limit && strings.HasSuffix(s, "\x00") {
					return quote(s[:limit])
				}
			}
		}
		if e.Slice3 {
			high, sameHigh := intValue(c, e.High)
			max, sameMax := intValue(c, e.Max)
			if !(sameHigh && sameMax && high == max) {
				if !sameExpr(c, e.High, e.Max) {
					return c.fail(e, "three-index slice has a capacity distinct from the Ziran slice bound")
				}
			}
		}
		low := c.expr(e.Low)
		if v, ok := intValue(c, e.Low); ok && v == 0 {
			basic, isBasic := c.info.TypeOf(e.X).Underlying().(*types.Basic)
			if !isBasic || basic.Info()&types.IsString == 0 {
				low = ""
			}
		}
		high := c.expr(e.High)
		if a, ok := c.info.TypeOf(e.X).Underlying().(*types.Array); ok {
			if n, ok := intValue(c, e.High); ok && n == a.Len() {
				high = ""
			}
		}
		return c.expr(e.X) + "[" + low + ":" + high + "]"
	case *ast.SelectorExpr:
		if obj := c.object(e.Sel); obj != nil && c.bindings[obj].module != nil && c.info.Selections[e] == nil {
			c.info.Types[e.Sel] = c.info.Types[e]
			return c.expr(e.Sel)
		}
		if c.vectorData(e) != nil {
			return c.fail(e, "owned vector backing storage requires a checked vector operation")
		}
		if sel := c.info.Selections[e]; sel != nil {
			return c.selection(e, sel)
		}
		if obj := c.object(e.Sel); obj != nil && obj.Pkg() != nil {
			if value, ok := obj.(*types.Const); ok {
				if text := constText(value.Val()); text != "" {
					return text
				}
			}
		}
	case *ast.TypeAssertExpr:
		return c.managedAssertion(e, false)
	case *ast.FuncLit:
		return c.managedLiteral(e)
	case *ast.CompositeLit:
		return c.literal(e)
	case *ast.CallExpr:
		return c.managedRoot(c.call(e), c.info.TypeOf(e))
	}
	return c.fail(exp, "Go expression %T has no supported checked lowering", exp)
}

func sameExpr(c *converter, a, b ast.Expr) bool {
	if a == nil || b == nil {
		return a == b
	}
	if x, ok := intValue(c, a); ok {
		y, ok := intValue(c, b)
		return ok && x == y
	}
	a, b = ast.Unparen(a), ast.Unparen(b)
	switch left := a.(type) {
	case *ast.Ident:
		right, ok := b.(*ast.Ident)
		return ok && c.object(left) != nil && c.object(left) == c.object(right)
	case *ast.SelectorExpr:
		right, ok := b.(*ast.SelectorExpr)
		return ok && c.object(left.Sel) == c.object(right.Sel) && sameExpr(c, left.X, right.X)
	case *ast.IndexExpr:
		right, ok := b.(*ast.IndexExpr)
		return ok && sameExpr(c, left.X, right.X) && sameExpr(c, left.Index, right.Index)
	case *ast.StarExpr:
		right, ok := b.(*ast.StarExpr)
		return ok && sameExpr(c, left.X, right.X)
	case *ast.UnaryExpr:
		right, ok := b.(*ast.UnaryExpr)
		return ok && left.Op == right.Op && left.Op != token.ARROW && sameExpr(c, left.X, right.X)
	case *ast.BinaryExpr:
		right, ok := b.(*ast.BinaryExpr)
		return ok && left.Op == right.Op && sameExpr(c, left.X, right.X) && sameExpr(c, left.Y, right.Y)
	case *ast.CallExpr:
		// Equal capacity bounds may contain the exporter's pure len/cap
		// conversions. Never merge calls that can change program state.
		right, ok := b.(*ast.CallExpr)
		if !ok || len(left.Args) != 1 || len(right.Args) != 1 || left.Ellipsis.IsValid() || right.Ellipsis.IsValid() {
			return false
		}
		if c.info.Types[left.Fun].IsType() && c.info.Types[right.Fun].IsType() {
			return types.Identical(c.info.TypeOf(left.Fun), c.info.TypeOf(right.Fun)) && sameExpr(c, left.Args[0], right.Args[0])
		}
		fn, other := ident(left.Fun), ident(right.Fun)
		if fn == nil || other == nil || c.object(fn) != c.object(other) {
			return false
		}
		obj := c.object(fn)
		return (obj == types.Universe.Lookup("len") || obj == types.Universe.Lookup("cap")) && sameExpr(c, left.Args[0], right.Args[0])
	}
	return false
}

func (c *converter) field(obj *types.Var) string {
	if name, ok := c.fields[obj]; ok {
		return name
	}
	name := obj.Name()
	if !c.active.generated && c.dependencies != nil && c.dependencies.files[obj.Pkg()] != nil {
		// Source dependency fields are implementation storage. Reserve an
		// identity-safe spelling before the Go exporter capitalizes fields.
		name = c.fresh("go_dependency_field_")
	}
	if c.active.generated && obj.Exported() {
		name = strings.ToLower(name[:1]) + name[1:]
		if reservedName(name) {
			// Keep an exported spelling when its lowercase form is a Zi
			// keyword; re-exporting it still produces the exact Go field.
			name = obj.Name()
		}
	}
	name = c.safeName(name)
	c.fields[obj] = name
	return name
}

func (c *converter) literal(e *ast.CompositeLit) string {
	t := c.info.TypeOf(e)
	switch u := t.Underlying().(type) {
	case *types.Map:
		if !c.active.generated {
			return c.managedMapLiteral(e, t, u)
		}
	case *types.Array:
		if !c.active.generated {
			if text, ok := c.placedArrayLiteral(e, t, u); ok {
				return text
			}
		}
		if int64(len(e.Elts)) > u.Len() {
			return c.fail(e, "array literal exceeds its checked bound")
		}
		var values []string
		for _, elt := range e.Elts {
			if _, keyed := elt.(*ast.KeyValueExpr); keyed {
				return c.fail(elt, "keyed array literal requires explicit placement")
			}
			values = append(values, c.exprAs(elt, u.Elem()))
		}
		if int64(len(e.Elts)) < u.Len() {
			return ".[" + strings.Join(values, ", ") + "]"
		}
		return c.typename(u.Elem(), e) + ".[" + strings.Join(values, ", ") + "]"
	case *types.Struct:
		if !c.active.generated && u.NumFields() == 0 {
			return "u8.[]"
		}
		var values []string
		for i, element := range e.Elts {
			if kv, ok := element.(*ast.KeyValueExpr); ok {
				id := ident(kv.Key)
				if id == nil {
					return c.fail(kv.Key, "record field is not an identifier")
				}
				obj, ok := c.object(id).(*types.Var)
				if !ok {
					return c.fail(id, "unresolved record field")
				}
				value := ""
				if c.managed != nil {
					value = c.exprAs(kv.Value, obj.Type())
				} else {
					value = c.expr(kv.Value)
				}
				values = append(values, c.field(obj)+" = "+value)
			} else {
				value := ""
				if c.managed != nil {
					value = c.exprAs(element, u.Field(i).Type())
				} else {
					value = c.expr(element)
				}
				values = append(values, c.field(u.Field(i))+" = "+value)
			}
		}
		return c.typename(t, e) + ".{" + strings.Join(values, ", ") + "}"
	case *types.Slice:
		if !c.active.generated {
			return c.managedSliceLiteral(e, t, u)
		}
		// The expression forces distinct backing storage even when the Go
		// source spells the same literal twice.
		if len(e.Elts) == 0 {
			typ := c.typename(t, e)
			funcName := c.foreign("builtin", "make", nil, []string{"isize"}, typ, "")
			return funcName + "(0)"
		}
	}
	return c.fail(e, "Go literal of %s has no supported checked lowering", t)
}

func (c *converter) symbol(exp ast.Expr) (string, string) {
	sel, ok := ast.Unparen(exp).(*ast.SelectorExpr)
	if !ok || c.info.Selections[sel] != nil {
		return "", ""
	}
	obj := c.object(sel.Sel)
	if obj == nil || obj.Pkg() == nil || c.localPackage(obj.Pkg()) {
		return "", ""
	}
	return obj.Pkg().Path(), obj.Name()
}

func (c *converter) args(values []ast.Expr) []string {
	args := make([]string, len(values))
	for i, arg := range values {
		args[i] = c.expr(arg)
	}
	return args
}

func (c *converter) argsAs(args []ast.Expr, expected types.Type) []string {
	values := make([]string, len(args))
	for i, arg := range args {
		values[i] = c.exprAs(arg, expected)
	}
	return values
}

func (c *converter) call(e *ast.CallExpr) string {
	if text, ok := c.managedJSONBytesConversion(e); ok {
		return text
	}
	if text, ok := c.managedJSONCall(e); ok {
		return text
	}
	if text, ok := c.managedOnceCall(e); ok {
		return text
	}
	if text, ok := c.managedBuilderCall(e); ok {
		return text
	}
	if selector, ok := ast.Unparen(e.Fun).(*ast.SelectorExpr); ok && c.info.Selections[selector] == nil {
		if obj := c.object(selector.Sel); obj != nil && c.bindings[obj].module != nil {
			c.info.Types[selector.Sel] = c.info.Types[selector]
			clone := *e
			clone.Fun = selector.Sel
			c.info.Types[&clone] = c.info.Types[e]
			return c.call(&clone)
		}
	}
	if text, ok := c.managedTupleArguments(e); ok {
		return text
	}
	if text, ok := c.managedFormat(e); ok {
		return text
	}
	if id := ident(e.Fun); id != nil {
		if fn, ok := c.object(id).(*types.Func); ok && c.localPackage(fn.Pkg()) && fn.Type().(*types.Signature).Variadic() {
			return c.variadicCall(e, fn)
		}
	}
	if id := ident(e.Fun); id != nil {
		if method, ok := c.boundMethods[c.object(id)]; ok {
			args := []string{method.receiver}
			if c.managed != nil {
				args = append([]string{"__go_execution"}, args...)
			}
			sig := method.function.Type().(*types.Signature)
			for i, arg := range e.Args {
				args = append(args, c.exprAs(arg, sig.Params().At(i).Type()))
			}
			return c.ref(method.function) + "(" + strings.Join(args, ", ") + ")"
		}
	}
	if text, ok := c.cForeignCall(e); ok {
		return text
	}
	if text, ok := c.cCallbackCall(e); ok {
		return text
	}
	if helper, ok := c.simdCallHelper(e); ok {
		return c.simdCall(e, helper)
	}
	if selector, ok := ast.Unparen(e.Fun).(*ast.SelectorExpr); ok {
		if bridge := c.hostCalls[c.object(selector.Sel)]; bridge != nil {
			if receiver := ident(selector.X); receiver != nil && c.object(receiver) == bridge.variable && !e.Ellipsis.IsValid() {
				return c.ref(c.object(selector.Sel)) + "(" + strings.Join(c.hostArgs(e, c.object(selector.Sel).Type().(*types.Signature)), ", ") + ")"
			}
		}
	}
	if selector, ok := ast.Unparen(e.Fun).(*ast.SelectorExpr); ok {
		if sel := c.info.Selections[selector]; sel != nil && sel.Kind() == types.MethodVal {
			return c.methodCall(selector, sel, e)
		}
	}
	if source := c.pointerCast(e); source != nil {
		return "cast(" + c.typeExpr(e.Fun) + ")(" + c.expr(source) + ")"
	}
	if text, ok := c.intrinsicCall(e); ok {
		return text
	}
	if pkg, _ := c.symbol(e.Fun); pkg == "unsafe" {
		return c.fail(e, "unsafe operation requires a complete checked TextView lowering")
	}
	if id := ident(e.Fun); id != nil {
		if obj, ok := c.object(id).(*types.Builtin); ok {
			if text, handled := c.nativeSliceBuiltin(e, obj.Name()); handled {
				return text
			}
		}
	}
	if e.Ellipsis.IsValid() {
		return c.fail(e, "variadic slice expansion is unsupported")
	}
	if c.active.generated && c.info.TypeOf(e.Fun) == types.Typ[types.String] && len(e.Args) == 1 {
		if view, ok := ast.Unparen(e.Args[0]).(*ast.SliceExpr); ok && c.vectorData(view.X) != nil {
			return c.fail(e, "owned text conversion requires its complete builder finish and reset lowering")
		}
	}
	if c.info.Types[e.Fun].IsType() {
		if !c.active.generated && len(e.Args) == 1 && nativeZeroStruct(c.info.TypeOf(e)) && nativeZeroStruct(c.info.TypeOf(e.Args[0])) {
			return c.expr(e.Args[0])
		}
		// An alias conversion preserves a managed function record. Emitting an
		// aggregate cast here loses its checked body in the native backends.
		if c.managed != nil && !c.active.generated && len(e.Args) == 1 && types.Identical(c.info.TypeOf(e.Fun), c.info.TypeOf(e.Args[0])) {
			if _, ok := c.info.TypeOf(e.Fun).Underlying().(*types.Signature); ok {
				return c.expr(e.Args[0])
			}
		}
		if len(e.Args) == 1 {
			if text, ok := c.managedConvert(e.Args[0], c.info.TypeOf(e.Fun)); ok {
				return text
			}
		}
		if text, ok := c.checkedIntegerCast(e); ok {
			return text
		}
		if c.active.generated && len(e.Args) == 1 && c.info.Types[e.Args[0]].Value == nil &&
			(types.Identical(c.info.TypeOf(e.Fun), c.info.TypeOf(e.Args[0])) ||
				c.scalarCastIdentity(c.info.TypeOf(e.Fun), c.info.TypeOf(e.Args[0]), e)) {
			return c.expr(e.Args[0])
		}
		if len(e.Args) != 1 {
			return c.fail(e, "type conversion requires one argument")
		}
		if c.info.TypeOf(e.Fun) == types.Typ[types.String] {
			if slice, ok := c.info.TypeOf(e.Args[0]).Underlying().(*types.Slice); ok && slice.Elem() == types.Typ[types.Uint8] {
				name := c.foreign("builtin", "string", nil, []string{"[]u8"}, "string", "")
				return name + "(" + c.expr(e.Args[0]) + ")"
			}
		}
		if c.active.generated {
			if inner, ok := ast.Unparen(e.Args[0]).(*ast.CallExpr); ok && c.castSource(inner) != nil &&
				types.Identical(c.info.TypeOf(e.Fun), c.info.TypeOf(inner)) {
				return c.call(inner)
			}
			if b := c.info.TypeOf(e.Fun); b == types.Typ[types.Int64] {
				if lenCall, ok := ast.Unparen(e.Args[0]).(*ast.CallExpr); ok {
					if id := ident(lenCall.Fun); id != nil && c.object(id) == types.Universe.Lookup("len") {
						switch c.info.TypeOf(lenCall.Args[0]).(type) {
						case *types.Array, *types.Slice, *types.Basic:
							return c.expr(lenCall.Args[0]) + ".count"
						}
					}
				}
			}
			if named, ok := c.info.TypeOf(e.Fun).(*types.Named); ok && len(c.enums[named.Obj()]) != 0 {
				if operation, ok := ast.Unparen(e.Args[0]).(*ast.BinaryExpr); ok && c.enumFlags[named.Obj()] && types.Identical(c.info.TypeOf(operation), named) {
					return c.expr(operation)
				}
				inner, _ := ast.Unparen(e.Args[0]).(*ast.CallExpr)
				if inner != nil && len(inner.Args) == 1 && c.info.Types[inner.Fun].IsType() {
					if types.Identical(c.info.TypeOf(inner.Fun), named) {
						return c.call(inner)
					}
					if id := ident(inner.Args[0]); id != nil && strings.HasPrefix(c.bindings[c.object(id)].name, c.bindings[named.Obj()].name+".") {
						return c.expr(id)
					}
				}
			}
		}
		if !c.active.generated && c.info.TypeOf(e.Args[0]) == types.Typ[types.UntypedNil] {
			if _, pointer := c.info.TypeOf(e).Underlying().(*types.Pointer); pointer {
				name := c.fresh("GoNativeNilPointer_")
				typ := c.typename(c.info.TypeOf(e), e)
				c.active.externs = append(c.active.externs, name+" :: () -> "+typ+" {value: "+typ+";return value}\n")
				return name + "()"
			}
		}
		return "cast(" + c.typeExpr(e.Fun) + ")(" + c.expr(e.Args[0]) + ")"
	}
	if c.active.generated {
		if source := c.castSource(e); source != nil {
			return "cast(" + c.typename(c.info.TypeOf(e), e) + ")(" + c.expr(source) + ")"
		}
	}
	if id := ident(e.Fun); id != nil {
		if obj, ok := c.object(id).(*types.Builtin); ok {
			return c.builtin(e, obj.Name())
		}
		if c.skippedObject(c.object(id)) {
			return c.fail(e, "generated helper %s is used outside its recognized lowering", id.Name)
		}
		var args []string
		localManaged := false
		if c.managed != nil {
			if fn, ok := c.object(id).(*types.Func); ok && c.localPackage(fn.Pkg()) {
				localManaged = true
				sig := fn.Type().(*types.Signature)
				for i, arg := range e.Args {
					if i >= sig.Params().Len() {
						return c.fail(e, "tuple call arguments require explicit checked result binding")
					}
					args = append(args, c.exprAs(arg, sig.Params().At(i).Type()))
				}
				args = append([]string{"__go_execution"}, args...)
			}
		}
		if !localManaged && c.managed != nil && c.object(id) != nil {
			if _, direct := c.object(id).(*types.Func); !direct {
				if sig, ok := c.object(id).Type().Underlying().(*types.Signature); ok {
					return c.managedInvokeValue(e, c.expr(id), sig)
				}
			}

			if sig, ok := c.object(id).Type().Underlying().(*types.Signature); ok {
				if sig.Variadic() {
					return c.fail(e, "indirect variadic calls need a managed invocation ABI")
				}
				localManaged = true
				args = []string{"__go_execution"}
				for i, arg := range e.Args {
					if i >= sig.Params().Len() {
						return c.fail(e, "indirect tuple arguments need checked result binding")
					}
					args = append(args, c.exprAs(arg, sig.Params().At(i).Type()))
				}
			}
		}
		if !localManaged {
			args = c.args(e.Args)
		}
		callee := ""
		if fn, ok := c.object(id).(*types.Func); ok && c.managed != nil && c.localPackage(fn.Pkg()) {
			callee = c.ref(fn)
		} else {
			callee = c.expr(id)
		}
		return callee + "(" + strings.Join(args, ", ") + ")"
	}
	if literal, ok := ast.Unparen(e.Fun).(*ast.FuncLit); ok && c.managed != nil {
		return c.managedInvokeValue(e, c.managedLiteral(literal), c.info.TypeOf(literal).(*types.Signature))
	}
	pkg, name := c.foreignSymbol(e.Fun)
	if pkg != "" {
		return c.foreignCall(e, pkg, name)
	}
	if selector, ok := ast.Unparen(e.Fun).(*ast.SelectorExpr); ok {
		if sel := c.info.Selections[selector]; sel != nil && sel.Kind() == types.MethodExpr {
			if c.managed != nil {
				return c.managedInvokeValue(e, c.selection(selector, sel), sel.Type().(*types.Signature))
			}
			var args []string
			if c.managed != nil {
				args = []string{"__go_execution"}
				sig := sel.Type().(*types.Signature)
				for i, arg := range e.Args {
					args = append(args, c.exprAs(arg, sig.Params().At(i).Type()))
				}
			} else {
				args = c.args(e.Args)
			}
			return c.selection(selector, sel) + "(" + strings.Join(args, ", ") + ")"
		}
	}
	if c.managed != nil && !c.active.generated {
		if sig, ok := c.info.TypeOf(e.Fun).Underlying().(*types.Signature); ok {
			return c.managedInvokeValue(e, c.expr(e.Fun), sig)
		}
	}
	return c.fail(e, "Go call needs a supported checked procedure or native binding")
}

// The exporter places some conversions in a typed, immediately invoked
// procedure so Go evaluates the conversion at runtime.
func (c *converter) castSource(call *ast.CallExpr) ast.Expr {
	literal, ok := ast.Unparen(call.Fun).(*ast.FuncLit)
	if !ok || len(call.Args) != 1 || len(literal.Body.List) != 1 {
		return nil
	}
	sig := c.info.TypeOf(literal).(*types.Signature)
	if sig.Params().Len() != 1 || sig.Results().Len() != 1 {
		return nil
	}
	conversion := returnedCall(literal.Body.List[0])
	if conversion == nil || len(conversion.Args) != 1 || !c.info.Types[conversion.Fun].IsType() ||
		!types.Identical(c.info.TypeOf(conversion.Fun), sig.Results().At(0).Type()) {
		return nil
	}
	if id := ident(conversion.Args[0]); id != nil && c.object(id) == sig.Params().At(0) {
		return call.Args[0]
	}
	return nil
}

// Conversions whose checked scalar spellings match describe one value.
// Native-width integers remain distinct from fixed-width integers.
func (c *converter) scalarCastIdentity(target, source types.Type, node ast.Expr) bool {
	tbasic, tok := types.Unalias(target).Underlying().(*types.Basic)
	sbasic, sok := types.Unalias(source).Underlying().(*types.Basic)
	if !tok || !sok {
		return false
	}
	integerFloat := types.IsInteger | types.IsFloat
	if tbasic.Info()&integerFloat == 0 || sbasic.Info()&integerFloat == 0 {
		return false
	}
	if tbasic.Info()&types.IsComplex != 0 || sbasic.Info()&types.IsComplex != 0 {
		return false
	}
	return c.typename(target, node) == c.typename(source, node)
}

func (c *converter) builtin(e *ast.CallExpr, name string) string {
	if text, ok := c.nativeSliceBuiltin(e, name); ok {
		return text
	}
	if text, ok := c.managedMapBuiltin(e, name); ok {
		return text
	}
	switch name {
	case "min", "max":
		if !c.active.generated {
			return c.nativeMinMax(e, name)
		}
	case "len", "cap":
		return c.collectionSize(e, name)
	case "print", "println":
		if c.err == nil {
			c.err = located("go2zi.builtin_print", c.fset.Position(e.Pos()),
				"Go builtin "+name+" requires Go runtime stderr formatting (including println spacing and runtime-specific float, pointer, and aggregate formats); no exact native Ziran lowering is available")
		}
		return ""
	case "panic":
		if !c.active.generated {
			return c.nativePanic(e)
		}
		fallthrough
	case "new", "make", "append", "copy", "delete", "clear":
		if name == "new" && c.managed != nil && !c.active.generated {
			return c.managedNew(e)
		}
		if name == "new" && c.active.generated && c.nativeNewAllocation(e) {
			return "New(" + c.typeExpr(e.Args[0]) + ")"
		}
		start := 0
		if name == "new" || name == "make" {
			start = 1
		}
		if name == "copy" {
			return c.fail(e, "%s requires a checked Go builtin binding that preserves native semantics", name)
		}
		if name == "append" && len(e.Args) != 2 {
			return c.fail(e, "multiple-value append needs a checked capacity-preserving lowering")
		}
		if name == "delete" || name == "clear" {
			if _, ok := c.info.TypeOf(e.Args[0]).Underlying().(*types.Map); !ok {
				return c.fail(e, "map required for %s", name)
			}
			c.active.stdlib["map_go"] = true
			operation := "MapDelete"
			if name == "clear" {
				operation = "MapClear"
			}
			return operation + "(" + strings.Join(c.args(e.Args), ", ") + ")"
		}
		var params []string
		result := ""
		if t := c.info.TypeOf(e); t != nil {
			if tuple, ok := t.(*types.Tuple); !ok || tuple.Len() != 0 {
				result = c.typename(t, e)
			}
		}
		if name == "new" {
			result = "*" + c.typeExpr(e.Args[0])
		} else if name == "make" {
			result = c.typeExpr(e.Args[0])
		}
		for _, arg := range e.Args[start:] {
			params = append(params, c.typename(types.Default(c.info.TypeOf(arg)), arg))
		}
		if name == "make" {
			for i := range params {
				params[i] = "isize"
			}
		}
		function := c.foreign("builtin", name, nil, params, result, "")
		return function + "(" + strings.Join(c.args(e.Args[start:]), ", ") + ")"
	}
	return c.fail(e, "Go builtin %s has no supported checked lowering", name)
}

func (c *converter) collectionSize(e *ast.CallExpr, name string) string {
	if c.active.generated && name == "len" {
		// Native Ziran counts export as int64(len(...)); call already recovers
		// that complete pattern. A bare len here is an existing Go builtin
		// foreign binding. Keep its type/profile and exact generated Go form.
		parameter := c.typename(c.info.TypeOf(e.Args[0]), e.Args[0])
		return c.foreign("builtin", "len", nil, []string{parameter}, "isize", "") + "(" + c.expr(e.Args[0]) + ")"
	}
	// go/types has already applied Go's non-evaluation rule for constant
	// array lengths/capacities, including nil pointers to fixed arrays.
	if value, ok := intValue(c, e); ok {
		return "cast(isize)(" + strconv.FormatInt(value, 10) + ")"
	}
	operand := e.Args[0]
	typ := c.info.TypeOf(operand)
	if named, ok := types.Unalias(typ).(*types.Named); ok && named.Obj().Pkg() != nil && named.Obj().Pkg() != c.pkg && name == "len" {
		// An imported Go type (for example net.IP) remains an opaque foreign
		// type in Ziran, even when its Go underlying type is a slice. Retain
		// that profile's existing typed builtin binding rather than inventing
		// a native record field on the opaque value.
		parameter := c.typename(typ, operand)
		return c.foreign("builtin", "len", nil, []string{parameter}, "isize", "") + "(" + c.expr(operand) + ")"
	}
	if c.managed != nil && !c.active.generated && name == "cap" {
		if _, slice := typ.Underlying().(*types.Slice); slice {
			return "(" + c.expr(operand) + ").capacity"
		}
	}
	underlying := typ.Underlying()
	if pointer, ok := underlying.(*types.Pointer); ok {
		underlying = pointer.Elem().Underlying()
	}
	if array, ok := underlying.(*types.Array); ok {
		// A call or channel receive in an array operand prevents constant
		// folding. Passing its value to this helper evaluates it exactly once,
		// even though the answer itself is known from the type.
		declaration := " :: (value: " + c.typename(typ, operand) + ") -> isize { unused value; return cast(isize)(" + strconv.FormatInt(array.Len(), 10) + "); }"
		helper := ""
		for _, previous := range c.active.externs {
			if strings.HasSuffix(previous, declaration) {
				helper = strings.TrimSuffix(previous, declaration)
				break
			}
		}
		if helper == "" {
			helper = c.fresh("GoArraySize_")
			c.active.externs = append(c.active.externs, helper+declaration)
		}
		return helper + "(" + c.expr(operand) + ")"
	}
	if name == "len" {
		switch underlying.(type) {
		case *types.Slice, *types.Basic:
			return "cast(isize)((" + c.expr(operand) + ").count)"
		case *types.Map:
			c.active.stdlib["map_go"] = true
			return "cast(isize)(MapCount(" + c.expr(operand) + "))"
		}
	}
	return c.fail(e, "%s requires Go slice capacity or channel state that a native Ziran slice does not retain", name)
}

func (c *converter) foreign(pkg, symbol string, names, params []string, result, attrs string) string {
	alias := c.library(pkg)
	args := make([]string, len(params))
	for i, typ := range params {
		name := fmt.Sprintf("arg%d", i)
		if len(names) > i {
			name = names[i]
		}
		args[i] = name + ": " + typ
	}
	signature := " :: (" + strings.Join(args, ", ") + ")"
	if result != "" {
		signature += " -> " + result
	}
	declaration := signature + attrs + " #foreign " + alias + " " + quote(symbol) + ";"
	for _, prev := range c.active.externs {
		if strings.HasSuffix(prev, declaration) {
			return strings.TrimSuffix(prev, declaration)
		}
	}
	name := c.fresh("GoCall_")
	c.active.externs = append(c.active.externs, name+declaration)
	return name
}

func (c *converter) foreignCall(e *ast.CallExpr, pkg, symbol string) string {
	return c.foreignCallAs(e, pkg, symbol, nil)
}

func (c *converter) exprAs(exp ast.Expr, expected types.Type) string {
	if text, ok := c.managedConvert(exp, expected); ok {
		return text
	}
	if call, ok := ast.Unparen(exp).(*ast.CallExpr); ok {
		if text, ok := c.managedFormat(call); ok {
			return c.managedRoot(text, c.info.TypeOf(exp))
		}
	}
	if c.active.generated && (expected == types.Typ[types.Float32] || expected == types.Typ[types.Float64]) && c.negativeZeroCall(exp) != nil {
		return c.negativeZeroReference(exp)
	}
	if call, ok := ast.Unparen(exp).(*ast.CallExpr); ok {
		if text, ok := c.intrinsicCall(call); ok {
			return text
		}
	}
	if expected != nil {
		if call, ok := ast.Unparen(exp).(*ast.CallExpr); ok {
			if pkg, symbol := c.foreignSymbol(call.Fun); pkg != "" && !c.info.Types[call.Fun].IsType() {
				return c.foreignCallAs(call, pkg, symbol, expected)
			}
		}
	}
	return c.managedRoot(c.managedRead(exp, c.expr(exp)), c.info.TypeOf(exp))
}

func (c *converter) foreignCallAs(e *ast.CallExpr, pkg, symbol string, expected types.Type) string {
	if text, ok := c.managedJSONCall(e); ok {
		return text
	}
	if text, ok := c.nativeSlicesCall(e, pkg, symbol); ok {
		return text
	}
	if text, ok := c.managedSort(e, pkg, symbol); ok {
		return text
	}
	if text, ok := c.managedUTF8(e, pkg, symbol); ok {
		return text
	}
	if c.nativeSliceForeignBoundary(e) {
		return c.fail(e, "Go slice boundary to %s.%s requires a checked capacity-preserving adapter", pkg, symbol)
	}
	sig, ok := c.info.TypeOf(e.Fun).(*types.Signature)
	if !ok || sig.Variadic() || sig.Results().Len() > 1 || sig.TypeParams().Len() != 0 || len(e.Args) != sig.Params().Len() {
		return c.fail(e, "Go call %s.%s needs checked variadic, generic, or multiple-result bindings", pkg, symbol)
	}
	if c.managed != nil && !c.active.generated {
		for i := 0; i < sig.Params().Len(); i++ {
			if _, ok := sig.Params().At(i).Type().Underlying().(*types.Signature); ok {
				return c.fail(e, "Go callback to %s.%s requires a managed native invocation adapter", pkg, symbol)
			}
		}
	}
	var params []string
	for i := 0; i < sig.Params().Len(); i++ {
		params = append(params, c.typename(c.nativeArgumentType(e.Args[i], sig.Params().At(i).Type()), e))
	}
	result := ""
	if sig.Results().Len() == 1 {
		resultType := sig.Results().At(0).Type()
		if expected != nil {
			resultType = expected
		}
		result = c.typename(resultType, e)
	}
	return c.foreign(pkg, symbol, nil, params, result, "") + "(" + strings.Join(c.args(e.Args), ", ") + ")"
}

func (c *converter) foreignStatement(e *ast.CallExpr, pkg, symbol, attrs string) string {
	if text, ok := c.managedJSONCall(e); ok {
		if attrs != "" {
			return c.fail(e, "native JSON v2: deferred coder calls require checked defer lowering")
		}
		return "unused " + text
	}
	if text, ok := c.managedOnceCall(e); ok {
		if attrs != "" {
			return c.fail(e, "deferred Go Once call requires checked defer lowering")
		}
		if sig, ok := c.info.TypeOf(e.Fun).(*types.Signature); ok && sig.Results().Len() != 0 {
			return "unused " + text
		}
		return text
	}
	if text, ok := c.nativeSlicesCall(e, pkg, symbol); ok {
		if attrs != "" {
			return c.fail(e, "deferred Go slice call requires checked defer lowering")
		}
		return "unused " + text
	}
	if text, ok := c.managedBuilderCall(e); ok {
		if attrs != "" {
			return c.fail(e, "deferred Go Builder method requires checked defer lowering")
		}
		if sig, ok := c.info.TypeOf(e.Fun).(*types.Signature); ok && sig.Results().Len() != 0 {
			return "unused " + text
		}
		return text
	}
	if text, ok := c.managedSort(e, pkg, symbol); ok {
		return text
	}
	if text, ok := c.managedUTF8(e, pkg, symbol); ok {
		if attrs != "" {
			return c.fail(e, "deferred Go UTF-8 call requires checked defer lowering")
		}
		return "unused " + text
	}
	if c.nativeSliceForeignBoundary(e) {
		return c.fail(e, "Go slice boundary to %s.%s requires a checked capacity-preserving adapter", pkg, symbol)
	}
	sig, ok := c.info.TypeOf(e.Fun).(*types.Signature)
	if !ok || e.Ellipsis.IsValid() || sig.TypeParams().Len() != 0 {
		return c.fail(e, "Go call %s.%s needs a typed variadic or generic binding", pkg, symbol)
	}
	if c.managed != nil && !c.active.generated {
		for i := 0; i < sig.Params().Len(); i++ {
			if _, ok := sig.Params().At(i).Type().Underlying().(*types.Signature); ok {
				return c.fail(e, "Go callback to %s.%s requires a managed native invocation adapter", pkg, symbol)
			}
		}
	}
	var params []string
	fixed := sig.Params().Len()
	if sig.Variadic() {
		fixed--
	}
	for i := range e.Args {
		var t types.Type
		if i < fixed {
			t = sig.Params().At(i).Type()
		} else {
			t = sig.Params().At(fixed).Type().(*types.Slice).Elem()
		}
		t = c.nativeArgumentType(e.Args[i], t)
		params = append(params, c.typename(t, e))
	}
	return c.foreign(pkg, symbol, nil, params, "", attrs) + "(" + strings.Join(c.args(e.Args), ", ") + ")"
}

// Go accepts concrete implementations at interface parameters. Preserve the
// checked argument type at a Ziran foreign boundary: separate opaque native
// declarations do not themselves imply Go interface assignability.
func (c *converter) nativeArgumentType(arg ast.Expr, expected types.Type) types.Type {
	if _, ok := expected.Underlying().(*types.Interface); ok {
		actual := c.info.TypeOf(arg)
		if basic, ok := actual.(*types.Basic); ok && basic.Info()&types.IsUntyped != 0 {
			return expected
		}
		if actual != nil && types.AssignableTo(actual, expected) {
			return actual
		}
	}
	return expected
}

func (c *converter) skippedObject(obj types.Object) bool {
	return c.helpers[obj]
}

func stringLiteral(c *converter, expr ast.Expr) (string, bool) {
	v := c.info.Types[expr].Value
	if v == nil || v.Kind() != constant.String {
		return "", false
	}
	return constant.StringVal(v), true
}

func (c *converter) printCall(call *ast.CallExpr) (string, bool) {
	pkg, name := c.symbol(call.Fun)
	if pkg != "fmt" || len(call.Args) == 0 || !c.active.generated {
		return "", false
	}
	format, ok := stringLiteral(c, call.Args[0])
	if !ok {
		return "", false
	}
	if name == "Print" && len(call.Args) == 1 {
		return "print(" + quote(strings.ReplaceAll(format, "%", "%%")) + ")", true
	}
	if name != "Printf" {
		return "", false
	}
	var chars strings.Builder
	var args []string
	for i := 0; i < len(format); i++ {
		if format[i] != '%' {
			chars.WriteByte(format[i])
			continue
		}
		i++
		if i >= len(format) {
			return "", false
		}
		verb := format[i]
		if verb == '%' {
			chars.WriteString("%%")
			continue
		}
		if !strings.ContainsRune("dtsc", rune(verb)) || 1+len(args) >= len(call.Args) {
			return "", false
		}
		arg := call.Args[1+len(args)]
		if inner, ok := ast.Unparen(arg).(*ast.CallExpr); ok && len(inner.Args) == 2 {
			if id := ident(inner.Fun); id != nil && id.Name == "formatFloat" && c.skippedObject(c.object(id)) {
				arg = inner.Args[0]
				if bits, ok := intValue(c, inner.Args[1]); ok && bits == 32 {
					if cast, ok := ast.Unparen(arg).(*ast.CallExpr); ok && len(cast.Args) == 1 && c.info.TypeOf(cast.Fun) == types.Typ[types.Float64] {
						arg = cast.Args[0]
					}
				}
			}
		}
		chars.WriteByte('%')
		args = append(args, c.expr(arg))
	}
	if len(args) != len(call.Args)-1 {
		return "", false
	}
	return "print(" + strings.Join(append([]string{quote(chars.String())}, args...), ", ") + ")", true
}

// zi2go drops the parentheses of a nested binary operand when its rank alone
// keeps the grouping. Retained parentheses there come from a same-type cast.
func exportRank(op token.Token) int {
	switch op {
	case token.LOR:
		return 1
	case token.LAND:
		return 2
	case token.EQL, token.NEQ, token.LSS, token.LEQ, token.GTR, token.GEQ:
		return 3
	case token.ADD, token.SUB, token.MUL, token.QUO, token.REM, token.SHL, token.SHR:
		return 4
	}
	return 0
}

func exportStripsParentheses(parent, inner token.Token) bool {
	p, i := exportRank(parent), exportRank(inner)
	if i == 0 || p == 0 || i < p || i == p && p != 1 && p != 2 {
		return false
	}
	return p != 1 || i != 2
}

func (c *converter) binaryOperand(exp ast.Expr, op token.Token) string {
	// Division and remainder wrap a minimum-s64 literal in the Go spelling
	// (-9223372036854775807 - 1). Recover it only in this operand context;
	// other constant expressions retain their original staging.
	if paren, ok := exp.(*ast.ParenExpr); ok && c.active.generated && (op == token.QUO || op == token.REM) {
		if subtraction, ok := paren.X.(*ast.BinaryExpr); ok && subtraction.Op == token.SUB {
			left, leftOK := intValue(c, subtraction.X)
			right, rightOK := intValue(c, subtraction.Y)
			if leftOK && rightOK && left == -9223372036854775807 && right == 1 {
				return "-9223372036854775808"
			}
		}
	}
	if paren, ok := exp.(*ast.ParenExpr); ok && c.active.generated && c.info.Types[paren].Value == nil {
		if inner, ok := paren.X.(*ast.BinaryExpr); ok && exportStripsParentheses(op, inner.Op) {
			if basic, ok := c.info.TypeOf(paren).(*types.Basic); ok && basic.Info()&types.IsUntyped == 0 {
				return "cast(" + c.typename(basic, paren) + ")" + c.expr(inner)
			}
		}
	}
	return c.expr(exp)
}
