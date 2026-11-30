package main

import (
	"bytes"
	"go/ast"
	"go/constant"
	"go/format"
	"go/token"
	"go/types"
)

// Zi interns equal scalar array literals by type and initializer text. Repeated
// references therefore recover the same backing table, including signed zero.
func (c *converter) constantTable(literal *ast.CompositeLit) bool {
	array, ok := c.info.TypeOf(literal).Underlying().(*types.Array)
	if !ok || array.Len() == 0 || int64(len(literal.Elts)) != array.Len() {
		return false
	}
	for _, element := range literal.Elts {
		if _, keyed := element.(*ast.KeyValueExpr); keyed {
			return false
		}
		if nested, ok := ast.Unparen(element).(*ast.CompositeLit); ok {
			if !c.constantTable(nested) {
				return false
			}
			continue
		}
		basic, ok := c.info.TypeOf(element).Underlying().(*types.Basic)
		if !ok || basic.Info()&(types.IsNumeric|types.IsBoolean) == 0 {
			return false
		}
		if c.info.Types[element].Value != nil {
			continue
		}
		if basic.Info()&types.IsFloat == 0 {
			return false
		}
		if !c.constantFloat(element) {
			return false
		}
	}
	return true
}

func (c *converter) constantFloat(exp ast.Expr) bool {
	if c.info.Types[exp].Value != nil {
		return true
	}
	switch e := ast.Unparen(exp).(type) {
	case *ast.UnaryExpr:
		return (e.Op == token.SUB || e.Op == token.ADD) && c.constantFloat(e.X)
	case *ast.CallExpr:
		if e.Ellipsis.IsValid() {
			return false
		}
		if c.info.Types[e.Fun].IsType() && len(e.Args) == 1 {
			return c.constantFloat(e.Args[0])
		}
		helper := c.callTarget(e)
		if helper == nil || !c.helpers[helper] {
			return false
		}
		if helper.Name() == "negativeZero" {
			return len(e.Args) == 0
		}
		return (helper.Name() == "float32Value" || helper.Name() == "float64Value") && len(e.Args) == 1 && c.constantFloat(e.Args[0])
	}
	return false
}

func (c *converter) negativeZeroConstant(spec *ast.ValueSpec) bool {
	if spec.Type != nil || len(spec.Names) != 1 || len(spec.Values) != 1 || c.uses[c.object(spec.Names[0])] != 0 {
		return false
	}
	call, ok := spec.Values[0].(*ast.CallExpr)
	if !ok || len(call.Args) != 0 || call.Ellipsis.IsValid() {
		return false
	}
	helper := c.callTarget(call)
	return helper != nil && helper.Name() == "negativeZero" && c.helpers[helper]
}

func (c *converter) indexNegativeZeroConstants() {
	c.negativeZeros = make(map[*ast.CallExpr]types.Object)
	for _, f := range c.files {
		if m := c.modules[f]; m == nil || !m.generated {
			continue
		}
		var constants []types.Object
		for _, decl := range f.Decls {
			if group, ok := decl.(*ast.GenDecl); ok && group.Tok == token.VAR {
				for _, spec := range group.Specs {
					value := spec.(*ast.ValueSpec)
					if c.negativeZeroConstant(value) {
						constants = append(constants, c.object(value.Names[0]))
					}
				}
			}
		}
		if len(constants) == 0 {
			continue
		}
		next := 0
		ast.Inspect(f, func(node ast.Node) bool {
			if value, ok := node.(*ast.ValueSpec); ok && c.negativeZeroConstant(value) {
				return false
			}
			if call, ok := node.(*ast.CallExpr); ok && len(call.Args) == 0 && c.negativeZeroCall(call) != nil {
				c.negativeZeros[call] = constants[next%len(constants)]
				next++
			}
			return true
		})
	}
}

func (c *converter) negativeZeroReference(exp ast.Expr) string {
	if obj := c.negativeZeros[c.negativeZeroCall(exp)]; obj != nil {
		return c.ref(obj)
	}
	return "-0.0"
}

func (c *converter) negativeZeroCall(exp ast.Expr) *ast.CallExpr {
	call, ok := ast.Unparen(exp).(*ast.CallExpr)
	if !ok {
		return nil
	}
	if c.info.Types[call.Fun].IsType() && len(call.Args) == 1 {
		target := c.info.TypeOf(call.Fun)
		if target != types.Typ[types.Float32] && target != types.Typ[types.Float64] {
			return nil
		}
		call, ok = ast.Unparen(call.Args[0]).(*ast.CallExpr)
	}
	if !ok || len(call.Args) != 0 || call.Ellipsis.IsValid() {
		return nil
	}
	helper := c.callTarget(call)
	if helper != nil && helper.Name() == "negativeZero" && c.helpers[helper] {
		return call
	}
	return nil
}

// Recover only the canonical checked conversion helper. A modified function
// must remain ordinary Go code; its name alone never establishes semantics.
func (c *converter) numericHelper(fn *ast.FuncDecl) bool {
	if fn.Recv != nil {
		return false
	}
	copy := *fn
	copy.Doc = nil
	var code bytes.Buffer
	if err := format.Node(&code, c.fset, &copy); err != nil {
		return false
	}
	var expected string
	switch fn.Name.Name {
	case "shiftCount":
		expected = `func shiftCount(s, w uint64) uint64 {
	if s >= w {
		panic("invalid shift count")
	}
	return s
}`
	case "floatToInt":
		expected = `func floatToInt(x float64, w uint, signed bool) uint64 {
	bits := w
	if signed {
		bits--
	}
	bound := float64(uint64(1)<<(bits-1)) * 2
	lower := float64(0)
	if signed {
		lower = -bound
	}
	if !(x >= lower && x < bound) {
		panic("float conversion out of range")
	}
	if signed {
		return uint64(int64(x))
	}
	return uint64(x)
}`
	case "float32Value":
		expected = `func float32Value(value float32) float32 { return value }`
	case "float64Value":
		expected = `func float64Value(value float64) float64 { return value }`
	case "negativeZero":
		expected = `func negativeZero() float64 {
	zero := 0.0
	return -zero
}`
	default:
		return false
	}
	if code.String() != expected {
		return false
	}
	sig := c.object(fn.Name).Type().(*types.Signature)
	parameters := []types.Type{types.Typ[types.Uint64], types.Typ[types.Uint64]}
	result := types.Type(types.Typ[types.Uint64])
	if fn.Name.Name == "floatToInt" {
		parameters = []types.Type{types.Typ[types.Float64], types.Typ[types.Uint], types.Typ[types.Bool]}
	} else if fn.Name.Name == "float32Value" || fn.Name.Name == "float64Value" {
		result = types.Typ[types.Float64]
		if fn.Name.Name == "float32Value" {
			result = types.Typ[types.Float32]
		}
		parameters = []types.Type{result}
	} else if fn.Name.Name == "negativeZero" {
		parameters, result = nil, types.Typ[types.Float64]
	}
	if sig.Variadic() || sig.Params().Len() != len(parameters) || sig.Results().Len() != 1 || !types.Identical(sig.Results().At(0).Type(), result) {
		return false
	}
	for i, parameter := range parameters {
		if !types.Identical(sig.Params().At(i).Type(), parameter) {
			return false
		}
	}
	valid := true
	ast.Inspect(fn.Body, func(n ast.Node) bool {
		if call, ok := n.(*ast.CallExpr); ok && !c.info.Types[call.Fun].IsType() {
			id := ident(call.Fun)
			if id == nil || c.object(id) != types.Universe.Lookup("panic") {
				valid = false
			}
		}
		return valid
	})
	return valid
}

func (c *converter) checkedShift(e *ast.BinaryExpr) ast.Expr {
	if !c.active.generated || (e.Op != token.SHL && e.Op != token.SHR) {
		return e.Y
	}
	call, ok := ast.Unparen(e.Y).(*ast.CallExpr)
	if !ok || len(call.Args) != 2 {
		return e.Y
	}
	helper := c.callTarget(call)
	if helper == nil || helper.Name() != "shiftCount" || !c.helpers[helper] {
		return e.Y
	}
	width, ok := intValue(c, call.Args[1])
	if !ok || width != c.sizes.Sizeof(c.info.TypeOf(e.X))*8 {
		return e.Y
	}
	source := call.Args[0]
	if widen, ok := ast.Unparen(source).(*ast.CallExpr); ok && len(widen.Args) == 1 &&
		c.info.Types[widen.Fun].IsType() && c.info.TypeOf(widen.Fun) == types.Typ[types.Uint64] &&
		types.Identical(c.info.TypeOf(widen.Args[0]).Underlying(), c.info.TypeOf(e.X).Underlying()) {
		source = widen.Args[0]
	}
	return source
}

func (c *converter) checkedIntegerCast(cast *ast.CallExpr) (string, bool) {
	if !c.active.generated || len(cast.Args) != 1 {
		return "", false
	}
	call, ok := ast.Unparen(cast.Args[0]).(*ast.CallExpr)
	if !ok || len(call.Args) != 3 {
		return "", false
	}
	helper := c.callTarget(call)
	if helper == nil || helper.Name() != "floatToInt" || !c.helpers[helper] {
		return "", false
	}
	target, ok := c.info.TypeOf(cast.Fun).Underlying().(*types.Basic)
	if !ok || target.Info()&types.IsInteger == 0 {
		return "", false
	}
	width, ok := intValue(c, call.Args[1])
	if !ok || width != c.sizes.Sizeof(target)*8 {
		return "", false
	}
	signed := c.info.Types[call.Args[2]].Value
	if signed == nil || signed.Kind() != constant.Bool || constant.BoolVal(signed) != (target.Info()&types.IsUnsigned == 0) {
		return "", false
	}
	source := call.Args[0]
	if widen, ok := ast.Unparen(source).(*ast.CallExpr); ok && len(widen.Args) == 1 &&
		c.info.Types[widen.Fun].IsType() && c.info.TypeOf(widen.Fun) == types.Typ[types.Float64] &&
		c.info.TypeOf(widen.Args[0]) == types.Typ[types.Float32] {
		source = widen.Args[0]
	}
	return "cast(" + c.typeExpr(cast.Fun) + ")(" + c.expr(source) + ")", true
}

func (c *converter) intrinsicCall(call *ast.CallExpr) (string, bool) {
	if typ := c.sizeofType(call); typ != nil {
		return "size_of(" + c.typeExpr(typ) + ")", true
	}
	if c.active.generated && len(call.Args) == 1 && !call.Ellipsis.IsValid() {
		if helper := c.callTarget(call); helper != nil && c.helpers[helper] &&
			(helper.Name() == "float32Value" || helper.Name() == "float64Value") {
			return c.expr(call.Args[0]), true
		}
	}
	if c.active.generated {
		if obj := c.textViewObject(call); obj != nil && c.textViews[obj] != "" {
			return c.textViews[obj], true
		}
	}
	if c.active.generated && len(call.Args) == 0 {
		if helper := c.callTarget(call); helper != nil && helper.Name() == "negativeZero" && c.helpers[helper] {
			return c.negativeZeroReference(call), true
		}
	}
	pkg, name := c.symbol(call.Fun)
	if pkg == "math" && name == "Sqrt" && len(call.Args) == 1 && c.usedNames["sqrt"] == 0 {
		return "sqrt(" + c.expr(call.Args[0]) + ")", true
	}
	return "", false
}

func (c *converter) sizeofType(call *ast.CallExpr) ast.Expr {
	if !c.active.generated || len(call.Args) != 1 || call.Ellipsis.IsValid() || !c.info.Types[call.Fun].IsType() || c.info.TypeOf(call) != types.Typ[types.Int64] {
		return nil
	}
	size, ok := ast.Unparen(call.Args[0]).(*ast.CallExpr)
	if !ok || len(size.Args) != 1 || size.Ellipsis.IsValid() {
		return nil
	}
	if pkg, name := c.symbol(size.Fun); pkg != "unsafe" || name != "Sizeof" {
		return nil
	}
	if value, ok := ast.Unparen(size.Args[0]).(*ast.StarExpr); ok {
		allocation, ok := ast.Unparen(value.X).(*ast.CallExpr)
		if !ok || len(allocation.Args) != 1 || allocation.Ellipsis.IsValid() {
			return nil
		}
		fn := ident(allocation.Fun)
		if fn != nil && c.object(fn) == types.Universe.Lookup("new") && c.info.Types[allocation.Args[0]].IsType() {
			return allocation.Args[0]
		}
	}
	if zero, ok := ast.Unparen(size.Args[0]).(*ast.CallExpr); ok && len(zero.Args) == 1 && !zero.Ellipsis.IsValid() && c.info.Types[zero.Fun].IsType() {
		if id := ident(zero.Args[0]); id != nil && c.object(id) == types.Universe.Lookup("nil") {
			switch c.info.TypeOf(zero).Underlying().(type) {
			case *types.Pointer, *types.Slice:
				return zero.Fun
			}
		}
	}
	return nil
}
