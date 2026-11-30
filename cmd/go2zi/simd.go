package main

import (
	"go/ast"
	"go/constant"
	"go/token"
	"go/types"
	"regexp"
	"strings"
)

// zi2go writes every reached std/simd operation as a lane-wise helper in
// ziran_simd.go and calls it by a name that encodes the operation, its memory
// form and its vector types. The inverse parses that name with the exporter's
// grammar and restores the checked Simd call, removing only the argument
// conversions the exporter adds for lanes, indices and shift counts.

var simdOperations = map[string]string{
	"add": "Add", "sub": "Sub", "mul": "Mul", "div": "Div", "add_sat": "AddSat", "sub_sat": "SubSat",
	"min": "Min", "max": "Max", "avg": "Average", "mul_high": "MulHigh", "mul_high_round": "MulHighRound",
	"and": "And", "or": "Or", "xor": "Xor", "and_not": "AndNot", "not": "Not", "abs": "Abs", "neg": "Neg",
	"sign": "Sign", "abs_diff": "AbsDiff", "eq": "Equal", "lt": "Less", "gt": "Greater", "select": "Select",
	"shl": "ShiftLeft", "shr": "ShiftRight", "shr_round": "ShiftRightRound", "shl_lanes": "ShiftLeftLanes",
	"shr_lanes": "ShiftRightLanes", "shl_bytes": "ShiftBytesLeft", "shr_bytes": "ShiftBytesRight",
	"align_bytes": "AlignBytes", "make": "Make", "splat": "Splat", "zero": "Zero", "lane": "Lane",
	"with_lane": "WithLane", "load": "Load", "load_low": "LoadLow", "store": "Store", "store_low": "StoreLow",
	"gather": "Gather", "widen_low": "WidenLow", "widen_high": "WidenHigh", "widen": "Widen", "narrow": "Narrow",
	"mul_wide_low": "MulWideLow", "mul_wide_high": "MulWideHigh", "madd": "MulAddPairs", "madd_sat": "MulAddPairsSat",
	"add_pairs": "AddPairs", "sad": "SumAbsDiff", "reduce_add": "ReduceAdd", "reduce_min": "ReduceMin",
	"reduce_max": "ReduceMax", "reduce_max_index": "ReduceMaxIndex", "all_zero": "AllZero",
	"byte_shuffle": "ByteShuffle", "shuffle": "Shuffle", "reinterpret": "Reinterpret", "convert": "Convert",
	"low": "Low", "high": "High", "combine": "Combine", "interleave_low": "InterleaveLow",
	"interleave_high": "InterleaveHigh",
}

var simdVectorName = regexp.MustCompile(`^[usf](8|16|32|64)x[0-9]+$`)

type simdHelper struct {
	op                         string
	first, second              string
	pointer, text, checked     bool
	typeArgument, memory, pair bool
}

func parseSimdHelper(name string) (simdHelper, bool) {
	var h simdHelper
	rest, ok := strings.CutPrefix(name, "zi_")
	if !ok {
		return h, false
	}
	var vectors []string
	for len(vectors) < 2 {
		at := strings.LastIndexByte(rest, '_')
		if at <= 0 || !simdVectorName.MatchString(rest[at+1:]) {
			break
		}
		vectors = append([]string{rest[at+1:]}, vectors...)
		rest = rest[:at]
	}
	if len(vectors) == 0 {
		return h, false
	}
	if trimmed, ok := strings.CutSuffix(rest, "_checked"); ok {
		h.checked, rest = true, trimmed
	}
	if trimmed, ok := strings.CutSuffix(rest, "_ptr"); ok {
		h.pointer, rest = true, trimmed
	}
	if trimmed, ok := strings.CutSuffix(rest, "_string"); ok {
		h.text, rest = true, trimmed
	}
	h.op = simdOperations[rest]
	if h.op == "" {
		return h, false
	}
	h.first, h.second = vectors[0], vectors[len(vectors)-1]
	switch h.op {
	case "Narrow", "Reinterpret", "Convert", "Gather":
		h.pair = true
	}
	switch h.op {
	case "Make", "Splat", "Zero", "Load", "LoadLow", "Narrow", "Reinterpret", "Convert":
		h.typeArgument = true
	}
	switch h.op {
	case "Load", "LoadLow", "Store", "StoreLow", "Gather":
		h.memory = true
	}
	if h.pair != (len(vectors) == 2) || (h.pointer || h.checked) && !h.memory || h.text && (h.op != "Load" && h.op != "LoadLow" || !strings.HasPrefix(h.first, "u8x")) {
		return h, false
	}
	return h, true
}

func simdLaneType(vector string) types.Type {
	lane := vector[:strings.IndexByte(vector, 'x')]
	return map[string]types.Type{
		"u8": types.Typ[types.Uint8], "s8": types.Typ[types.Int8], "u16": types.Typ[types.Uint16], "s16": types.Typ[types.Int16],
		"u32": types.Typ[types.Uint32], "s32": types.Typ[types.Int32], "u64": types.Typ[types.Uint64], "s64": types.Typ[types.Int64],
		"f32": types.Typ[types.Float32], "f64": types.Typ[types.Float64],
	}[lane]
}

// The generated helper file is exporter-owned. Its declarations are only the
// lane-wise operations and their private support routines.
func (c *converter) indexSimdFile(f *ast.File) error {
	for _, decl := range f.Decls {
		switch d := decl.(type) {
		case *ast.FuncDecl:
			if d.Recv != nil || !strings.HasPrefix(d.Name.Name, "zi_") {
				return c.unsupported(decl, "unexpected declaration in generated SIMD helpers")
			}
			if c.simdHelpers == nil {
				c.simdHelpers = make(map[types.Object]simdHelper)
			}
			if helper, ok := parseSimdHelper(d.Name.Name); ok {
				c.simdHelpers[c.object(d.Name)] = helper
			}
		case *ast.GenDecl:
			if d.Tok != token.IMPORT && d.Tok != token.TYPE && d.Tok != token.VAR {
				return c.unsupported(decl, "unexpected declaration in generated SIMD helpers")
			}
		}
	}
	c.skipped[f] = true
	return nil
}

func (c *converter) simdCallHelper(e *ast.CallExpr) (simdHelper, bool) {
	fn := ident(e.Fun)
	if fn == nil || c.simdHelpers == nil {
		return simdHelper{}, false
	}
	helper, ok := c.simdHelpers[c.object(fn)]
	return helper, ok
}

// The vector type a helper call produces, for typed generated declarations.
func (c *converter) simdResult(exp ast.Expr) string {
	call, ok := ast.Unparen(exp).(*ast.CallExpr)
	if !ok {
		return ""
	}
	helper, ok := c.simdCallHelper(call)
	if !ok {
		return ""
	}
	if _, array := c.info.TypeOf(call).Underlying().(*types.Array); !array {
		return ""
	}
	switch helper.op {
	case "Make", "Splat", "Zero", "Load", "LoadLow":
		return helper.first
	}
	return helper.second
}

func (c *converter) unwrapConversion(exp ast.Expr, t types.Type) ast.Expr {
	call, ok := ast.Unparen(exp).(*ast.CallExpr)
	if !ok || len(call.Args) != 1 || !c.info.Types[call.Fun].IsType() || !types.Identical(c.info.TypeOf(call.Fun), t) {
		return exp
	}
	return call.Args[0]
}

func (c *converter) simdCall(e *ast.CallExpr, helper simdHelper) string {
	if e.Ellipsis.IsValid() {
		return c.fail(e, "SIMD helper call cannot expand a slice")
	}
	c.active.simd = true
	args := append([]ast.Expr(nil), e.Args...)
	var parts []string
	if helper.typeArgument {
		switch helper.op {
		case "Make", "Splat", "Zero", "Load", "LoadLow":
			parts = append(parts, helper.first)
		default:
			parts = append(parts, helper.second)
		}
	}
	switch helper.op {
	case "Make", "Splat":
		for i := range args {
			args[i] = c.unwrapConversion(args[i], simdLaneType(helper.first))
		}
	case "Lane":
		if len(args) == 2 {
			args[1] = c.unwrapConversion(args[1], types.Typ[types.Int])
		}
	case "WithLane":
		if len(args) == 3 {
			args[1] = c.unwrapConversion(args[1], types.Typ[types.Int])
			args[2] = c.unwrapConversion(args[2], simdLaneType(helper.first))
		}
	case "Load", "LoadLow", "Store", "StoreLow":
		if len(args) >= 2 {
			args[1] = c.unwrapConversion(args[1], types.Typ[types.Int64])
		}
		// Array memory is exported as a whole view of the array itself.
		if view, ok := ast.Unparen(args[0]).(*ast.SliceExpr); ok && view.Low == nil && view.High == nil && !view.Slice3 {
			if _, array := c.info.TypeOf(view.X).Underlying().(*types.Array); array {
				args[0] = view.X
			}
		}
	case "Select":
		if len(args) == 3 {
			if call, ok := ast.Unparen(args[0]).(*ast.CallExpr); ok && len(call.Args) == 1 {
				if mask, ok := c.simdCallHelper(call); ok && mask.op == "Reinterpret" {
					args[0] = call.Args[0]
				}
			}
		}
	}
	for i, arg := range args {
		if i == 1 && (helper.op == "ShiftLeft" || helper.op == "ShiftRight" || helper.op == "ShiftRightRound") {
			parts = append(parts, c.simdCount(arg))
			continue
		}
		parts = append(parts, c.expr(arg))
	}
	return c.simdAlias() + "." + helper.op + "(" + strings.Join(parts, ", ") + ")"
}

// Shift counts are exported as unsigned 64-bit values: a negative literal
// becomes its two's-complement constant and other counts a uint64 conversion.
func (c *converter) simdCount(exp ast.Expr) string {
	inner := c.unwrapConversion(exp, types.Typ[types.Uint64])
	if value := c.info.Types[inner].Value; value != nil && value.Kind() == constant.Int {
		if bits, exact := constant.Uint64Val(value); exact && bits >= 1<<63 {
			return constant.MakeInt64(int64(bits)).ExactString()
		}
		return value.ExactString()
	}
	return c.expr(inner)
}

func (c *converter) simdAlias() string {
	return "Simd"
}

// A constant, its conversion, or a pure SIMD operation on such operands reads
// no state and cannot fail, so a staged capture may move after it.
func (c *converter) inert(exp ast.Expr) bool {
	if c.info.Types[exp].Value != nil {
		return true
	}
	call, ok := ast.Unparen(exp).(*ast.CallExpr)
	if !ok || call.Ellipsis.IsValid() {
		return false
	}
	if c.info.Types[call.Fun].IsType() {
		return len(call.Args) == 1 && c.inert(call.Args[0])
	}
	helper, ok := c.simdCallHelper(call)
	if !ok || helper.memory {
		return false
	}
	for _, arg := range call.Args {
		if !c.inert(arg) {
			return false
		}
	}
	return true
}

func (c *converter) inertArgumentRead(obj types.Object, stmt ast.Stmt) bool {
	call := statementCall(stmt)
	if call == nil || !c.staticCall(call) {
		return false
	}
	for _, arg := range call.Args {
		if c.firstRead(obj, arg) {
			return true
		}
		if !c.inert(arg) {
			return false
		}
	}
	return false
}
