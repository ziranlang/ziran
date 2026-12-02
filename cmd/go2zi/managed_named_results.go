package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"io"
)

func hasNamedResults(sig *types.Signature) bool {
	return sig.Results().Len() > 0 && sig.Results().At(0).Name() != ""
}

func (c *converter) managedNamedResultsCheck(sig *types.Signature, body *ast.BlockStmt) bool {
	if !hasNamedResults(sig) {
		return true
	}
	if c.managed == nil || c.active.generated {
		c.fail(body, "named Go results require managed native return storage")
		return false
	}
	// Existing native defer adapters return a saved value before cleanup. Named
	// results need to be read after deferred mutations, so retain a hard boundary
	// until the general deferred-call epilogue is implemented. Nested functions
	// have their own result storage and are checked separately.
	ast.Inspect(body, func(n ast.Node) bool {
		if _, ok := n.(*ast.FuncLit); ok {
			return false
		}
		if d, ok := n.(*ast.DeferStmt); ok {
			c.fail(d, "named Go results with defer require a checked deferred return epilogue")
			return false
		}
		return true
	})
	return c.err == nil
}

func (c *converter) managedNamedResultsBegin(sig *types.Signature, node ast.Node, out io.Writer) {
	if !hasNamedResults(sig) {
		return
	}
	c.namedResults = make([]*types.Var, sig.Results().Len())
	for i := range c.namedResults {
		obj := sig.Results().At(i)
		if obj.Name() == "_" {
			// Blank result names still have a zero value for a bare return, but must
			// never alias each other or the Go blank identifier.
			name := c.fresh("go_blank_result_")
			obj = types.NewVar(node.Pos(), c.pkg, name, obj.Type())
			c.bindings[obj] = binding{name: name}
		}
		c.namedResults[i] = obj
		if !c.managedHeapBind(obj, "", out, 1) {
			writeLine(out, 1, c.ref(obj)+": "+c.typename(obj.Type(), node))
			c.managedBinding(obj, out)
		}
	}
}

func (c *converter) managedNamedResultsReturn(s *ast.ReturnStmt, out io.Writer, depth int) bool {
	if len(c.namedResults) == 0 {
		return false
	}
	values := make([]string, len(c.namedResults))
	var tuple *types.Tuple
	if len(s.Results) == 1 {
		tuple, _ = c.info.TypeOf(s.Results[0]).(*types.Tuple)
	}
	if len(s.Results) != 0 && tuple == nil && len(s.Results) != len(values) || tuple != nil && tuple.Len() != len(values) {
		c.fail(s, "named result return requires checked matching arity")
		return true
	}
	packet := ""
	if tuple != nil {
		packet = c.fresh("go_named_return_packet_")
		writeLine(out, depth, packet+" := "+c.exprAs(s.Results[0], c.resultType))
		// exprAs converted the packet to this procedure's checked result types.
		tuple = c.resultType.(*types.Tuple)
	}
	for i, obj := range c.namedResults {
		var value string
		switch {
		case tuple != nil:
			value = c.managedRoot(c.managedResultProjection(tuple, packet, i, s), obj.Type())
		case len(s.Results) == 0:
			value = c.managedRoot(c.ref(obj), obj.Type())
		default:
			value = c.exprAs(s.Results[i], obj.Type())
		}
		values[i] = c.fresh("go_named_return_value_")
		writeLine(out, depth, values[i]+": "+c.typename(obj.Type(), s)+" = "+value)
	}
	// Save all operands first, then assign in order. Captured/addressed result
	// variables retain their cells, including when a returned closure observes
	// an explicit return assignment after its creation.
	if len(s.Results) != 0 {
		for i, obj := range c.namedResults {
			writeLine(out, depth, c.ref(obj)+" = "+values[i])
			c.managedBinding(obj, out)
		}
	}
	if len(values) == 1 {
		writeLine(out, depth, "return "+values[0])
		return true
	}
	result := c.fresh("go_named_return_result_")
	writeLine(out, depth, result+": "+c.typename(c.resultType, s))
	for i, value := range values {
		writeLine(out, depth, fmt.Sprintf("%s.value_%d=%s", result, i, c.managedResultStoredValue(c.namedResults[i].Type(), value, s)))
	}
	writeLine(out, depth, "return "+result)
	return true
}
