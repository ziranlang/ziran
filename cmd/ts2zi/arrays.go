package main

import (
	"fmt"
	"strconv"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

func numericArrayType(check *checker.Checker, typ *checker.Type) bool {
	if typ == nil || !check.IsArrayType(typ) {
		return false
	}
	kinds := scalarKinds(check.GetElementTypeOfArrayType(typ))
	return kinds == scalarNumber || kinds == scalarNumber|scalarUndefined
}

func (l *lowerer) numericArrayType(typ *checker.Type) bool {
	return !l.nativeText && numericArrayType(l.check, typ)
}

func managedArrayType(check *checker.Checker, typ *checker.Type) bool {
	if typ == nil || typ.Flags()&checker.TypeFlagsObject == 0 || !check.IsArrayType(typ) {
		return false
	}
	if numericArrayType(check, typ) {
		return true
	}
	element := check.GetElementTypeOfArrayType(typ)
	if element == nil {
		return false
	}
	if scalarKinds(element) != 0 {
		return true
	}
	if element.Flags()&checker.TypeFlagsObject == 0 {
		return false
	}
	if len(check.GetSignaturesOfType(element, checker.SignatureKindCall)) != 0 {
		return true
	}
	if element.IsClass() || recordValueType(check, element) {
		return true
	}
	if check.IsArrayType(element) {
		return managedArrayType(check, element)
	}
	return false
}

func (l *lowerer) activateNumericArrays(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindVariableDeclaration, ast.KindParameter, ast.KindArrayLiteralExpression,
		ast.KindNewExpression, ast.KindCallExpression:
		if !l.nativeText && managedArrayType(l.check, l.check.GetTypeAtLocation(node)) || l.arrayStaticMethod(node) == "isArray" {
			l.closureValues = true
			l.numericArrays = true
			return true
		}
	}
	return node.ForEachChild(l.activateNumericArrays)
}

func (l *lowerer) arrayStage(node *ast.Node, value string) string {
	stage := l.closureTemp("__ts_array_operand")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), stage + " := " + value})
	return stage
}

func (l *lowerer) arrayReceiver(node *ast.Node) string {
	return l.arrayStage(node, l.closureFrameValue(node, l.expressionWithTag(node, true)))
}

func (l *lowerer) arrayKey(node *ast.Node) string {
	if scalarKinds(l.check.GetTypeAtLocation(node)) == scalarNumber {
		return l.scalarValue(node)
	}
	if node.Kind == ast.KindStringLiteral {
		if n, err := strconv.ParseUint(node.Text(), 10, 32); err == nil && strconv.FormatUint(n, 10) == node.Text() {
			return l.scalarOperation("Number") + fmt.Sprintf("(%d.0)", n)
		}
	}
	return l.fail(node, "array.property_key", "array property needs a numeric key or a canonical index literal")
}

func (l *lowerer) arrayElementReference(node *ast.Node) (string, string) {
	access := node.AsElementAccessExpression()
	if node.Flags&ast.NodeFlagsOptionalChain != 0 {
		return l.fail(node, "array.optional_access", "optional array access requires a nullable managed array"), ""
	}
	receiver := l.arrayReceiver(access.Expression)
	key := l.arrayStage(access.ArgumentExpression, l.arrayKey(access.ArgumentExpression))
	return receiver, key
}

func (l *lowerer) arrayPropertyPresence(key, receiver *ast.Node) string {
	if key.Kind == ast.KindStringLiteral && key.Text() == "length" {
		l.arrayReceiver(receiver)
		return "true"
	}
	name := l.arrayStage(key, l.arrayKey(key))
	value := l.arrayReceiver(receiver)
	return l.closuresOperation("ArrayLookup") + "(" + value + ", " + name + ").present"
}

func (l *lowerer) arrayMember(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindElementAccessExpression, ast.KindPropertyAccessExpression:
		return l.closureArrayElements(l.check.GetTypeAtLocation(node.Expression())) != nil
	}
	return false
}

func (l *lowerer) arrayNeedsStatements(node *ast.Node) bool {
	if l.nativeText || node == nil {
		return false
	}
	switch node.Kind {
	case ast.KindElementAccessExpression, ast.KindPropertyAccessExpression:
		if l.arrayMember(node) {
			return true
		}
	case ast.KindArrayLiteralExpression, ast.KindNewExpression, ast.KindCallExpression:
		if l.numericArrayType(l.check.GetTypeAtLocation(node)) {
			return true
		}
	case ast.KindBinaryExpression:
		if node.AsBinaryExpression().OperatorToken.Kind == ast.KindInKeyword && l.numericArrayType(l.check.GetTypeAtLocation(node.AsBinaryExpression().Right)) {
			return true
		}
	}
	return node.ForEachChild(l.arrayNeedsStatements)
}

func (l *lowerer) arrayNumberBinding(symbol *ast.Symbol) bool {
	if !l.numericArrays || symbol == nil || scalarKinds(l.declaredType(symbol)) != scalarNumber {
		return false
	}
	declaration := symbol.ValueDeclaration()
	return declaration != nil && !ast.GetSourceFileOfNode(declaration).IsDeclarationFile &&
		(declaration.Kind == ast.KindVariableDeclaration || declaration.Kind == ast.KindParameter) &&
		ast.GetSourceFileOfNode(declaration) == l.file
}

func (l *lowerer) emitArrayNumberParameter(parameter *ast.Node, index int, name string, binding *bindingCell) {
	value := l.arrayStage(parameter, fmt.Sprintf("(ifx frame.argumentCount > %d then frame.arguments[%d] else %s())", index, index, l.scalarOperation("Undefined")))
	if initializer := parameter.Initializer(); initializer != nil {
		l.line(parameter, "if "+value+".tag == .Undefined {")
		l.line(initializer, value+" = "+l.scalarValue(initializer))
		l.line(parameter, "}")
	}
	if binding != nil && binding.cell {
		l.closureCellAlloc(binding, parameter, value, true)
		return
	}
	l.line(parameter, name+": "+l.closureValueType()+" = "+value)
}

func (l *lowerer) arrayNumericUpdate(old, operator string, right *ast.Node) string {
	operand := "1.0"
	if right != nil {
		operand = l.expression(right)
	}
	return l.scalarOperation("Number") + "(" + l.scalarOperation("NumberProjection") + "(" + old + ") " + operator + " (" + operand + "))"
}

func (l *lowerer) standardValue(callee *ast.Node, name string) bool {
	callee = unwrapParens(callee)
	if callee.Kind != ast.KindIdentifier || callee.Text() != name {
		return false
	}
	symbol := l.check.GetSymbolAtLocation(callee)
	if symbol == nil || symbol.ValueDeclaration() == nil {
		return false
	}
	file := ast.GetSourceFileOfNode(symbol.ValueDeclaration())
	return l.program.IsSourceFileDefaultLibrary(file.PathKey())
}

func (l *lowerer) arrayStaticMethod(node *ast.Node) string {
	if node.Kind != ast.KindCallExpression || l.nativeText {
		return ""
	}
	member := unwrapParens(node.Expression())
	if member.Kind != ast.KindPropertyAccessExpression || !l.standardValue(member.Expression(), "Array") {
		return ""
	}
	if name := member.Name().Text(); name == "isArray" || name == "of" && l.closureArrayElements(l.check.GetTypeAtLocation(node)) != nil {
		return name
	}
	return ""
}

func (l *lowerer) standardArraySignature(node *ast.Node) bool {
	signature := l.check.GetResolvedSignature(node)
	return signature != nil && signature.Declaration() != nil &&
		l.program.IsSourceFileDefaultLibrary(ast.GetSourceFileOfNode(signature.Declaration()).PathKey())
}

func (l *lowerer) arrayStaticCall(node *ast.Node, method string) string {
	if !l.standardArraySignature(node) {
		return l.fail(node, "array.method_dispatch", "array method access requires a standard Array declaration")
	}
	if method == "of" {
		return l.arrayWithElements(node, node.Arguments())
	}
	arguments := node.Arguments()
	if len(arguments) != 1 || arguments[0].Kind == ast.KindSpreadElement {
		return l.fail(node, "array.is_array_arguments", "Array.isArray requires one value")
	}
	return l.closuresOperation("ArrayIsArray") + "(" + l.closureArgumentValue(arguments[0]) + ")"
}

func (l *lowerer) arrayThrowInvalidLength(node *ast.Node, condition string) {
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), "if " + condition + " {"},
		emittedLine{l.span(node), "__ts_classes.ThrowArrayLength(__ts_execution, " + classIntrinsics + ", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"},
		emittedLine{l.span(node), l.closureGuardText(node)},
		emittedLine{l.span(node), "}"})
}

func hasArraySpread(elements []*ast.Node) bool {
	for _, element := range elements {
		if element.Kind == ast.KindSpreadElement {
			return true
		}
	}
	return false
}

func (l *lowerer) arraySpreadLiteral(node *ast.Node, elements []*ast.Node) string {
	array := l.arrayStage(node, l.closureFrameValue(node, l.closuresOperation("ArrayNew")+"(__ts_execution, 0)"))
	for _, element := range elements {
		var call string
		switch element.Kind {
		case ast.KindOmittedExpression:
			call = l.closuresOperation("ArrayAppendHole") + "(" + array + ")"
		case ast.KindSpreadElement:
			source := element.Expression()
			if l.closureArrayElements(l.check.GetTypeAtLocation(source)) == nil {
				return l.fail(element, "array.spread_iterator", "array spread requires a managed array iterator")
			}
			value := l.arrayReceiver(source)
			call = l.closuresOperation("ArrayAppendIterable") + "(__ts_execution, " + array + ", " + value + ")"
		default:
			value := l.arrayStage(element, l.scalarValue(element))
			call = l.closuresOperation("ArrayAppend") + "(__ts_execution, " + array + ", " + value + ")"
		}
		l.arrayThrowInvalidLength(element, "!"+call)
	}
	return array
}

func (l *lowerer) constructArray(node *ast.Node) string {
	arguments := node.Arguments()
	var call string
	switch {
	case hasArraySpread(arguments):
		items := l.arraySpreadLiteral(node, arguments)
		call = l.closuresOperation("ArrayConstructIterable") + "(__ts_execution, " + items + ")"
	case len(arguments) == 1:
		call = l.closuresOperation("ArrayConstructSingleton") + "(__ts_execution, " + l.scalarValue(arguments[0]) + ")"
	default:
		return l.arrayWithElements(node, arguments)
	}
	value := l.arrayStage(node, call)
	l.arrayThrowInvalidLength(node, value+".tag == .Undefined")
	return l.closureFrameValue(node, value)
}

func (l *lowerer) arrayReadLengthValue(receiver string) string {
	return "cast(float64)(" + l.closuresOperation("ArrayLength") + "(" + receiver + "))"
}

func (l *lowerer) arrayResize(node *ast.Node, receiver, value string) string {
	length := l.arrayStage(node, l.closuresOperation("ArrayLengthIndex")+"("+value+")")
	l.arrayThrowInvalidLength(node, length+" < 0")
	return l.closuresOperation("ArrayResize") + "(" + receiver + ", " + length + ")"
}

func (l *lowerer) arrayWriteLength(left, right *ast.Node) string {
	receiver := l.arrayReceiver(left.Expression())
	return l.arrayResize(left, receiver, l.scalarValue(right))
}

func (l *lowerer) arrayForOf(node *ast.Node) {
	loop := node.AsForInOrOfStatement()
	if loop.AwaitModifier != nil || loop.Initializer.Kind != ast.KindVariableDeclarationList || loop.Initializer.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) == 0 {
		l.fail(node, "array.iterator_binding", "array for-of requires a let or const binding")
		return
	}
	decl := loop.Initializer.AsVariableDeclarationList().Declarations.Nodes[0]
	if decl.Name().Kind != ast.KindIdentifier {
		l.fail(decl, "array.iterator_destructure", "array for-of destructuring requires iterator binding patterns")
		return
	}
	l.line(node, "{")
	receiver := l.arrayReceiver(loop.Expression)
	l.flushClosurePending()
	index := l.closureTemp("__ts_array_index")
	l.line(node, index+": s64 = 0")
	length := l.closuresOperation("ArrayLength") + "(" + receiver + ")"
	l.line(node, "while "+l.loopLabel()+index+" < "+length+" {")
	value := l.closuresOperation("ArrayGet") + "(" + receiver + ", " + l.scalarOperation("Number") + "(cast(float64)" + index + "))"
	symbol := l.check.GetSymbolOfDeclaration(decl)
	if binding := l.capturedBinding(symbol); binding != nil && binding.cell {
		l.closureCellAlloc(binding, decl, value, true)
	} else {
		l.line(decl, l.binding(decl.Name())+": "+l.closureValueType()+" = "+value)
	}
	step := loopStep{text: index + " += 1"}
	l.loopBody(loop.Statement, step)
	l.emitLoopStep(step, node)
	l.line(node, "}")
	l.line(node, "}")
}

func (l *lowerer) arrayLengthAccess(node *ast.Node) bool {
	if !l.arrayMember(node) || node.Flags&ast.NodeFlagsOptionalChain != 0 {
		return false
	}
	switch node.Kind {
	case ast.KindPropertyAccessExpression:
		return node.Name().Text() == "length"
	case ast.KindElementAccessExpression:
		key := unwrapParens(node.AsElementAccessExpression().ArgumentExpression)
		return key.Kind == ast.KindStringLiteral && key.Text() == "length"
	}
	return false
}

func (l *lowerer) arrayReadLength(node *ast.Node) string {
	receiver := l.arrayReceiver(node.Expression())
	return l.arrayStage(node, l.arrayReadLengthValue(receiver))
}

func (l *lowerer) arraySignature(signature *checker.Signature) bool {
	if l.closureArrayElements(l.check.GetReturnTypeOfSignature(signature)) != nil {
		return true
	}
	for _, parameter := range signature.Parameters() {
		if l.closureArrayElements(l.declaredType(parameter)) != nil {
			return true
		}
	}
	return false
}

func (l *lowerer) arrayVisit(node, member *ast.Node, kind string) string {
	arguments := node.Arguments()
	if len(arguments) < 1 || len(arguments) > 2 || hasArraySpread(arguments) {
		return l.fail(node, "array.callback_arguments", "Array callback methods require a callback and an optional receiver")
	}
	if kind == "Map" && l.closureArrayElements(l.check.GetTypeAtLocation(node)) == nil {
		return l.fail(node, "array.map_result", "managed Array.map requires a managed array result")
	}
	receiver := l.arrayReceiver(member.Expression())
	callback := l.arrayStage(arguments[0], l.closureFrameValue(arguments[0], l.closureArgumentValue(arguments[0])))
	thisValue := l.scalarOperation("Undefined") + "()"
	if len(arguments) == 2 {
		argument := arguments[1]
		thisValue = l.arrayStage(argument, l.closureFrameValue(argument, l.closureArgumentValue(argument)))
	}
	result := l.arrayStage(node, l.closuresOperation("ArrayVisit")+"(__ts_execution, "+receiver+", ."+kind+", "+callback+", "+thisValue+", "+l.closureCompletionPtr()+")")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), l.closureGuardText(node)})
	return result
}

func (l *lowerer) arrayBuiltinCall(node *ast.Node, keepTag bool) string {
	member := node.Expression()
	if node.Flags&ast.NodeFlagsOptionalChain != 0 || member.Flags&ast.NodeFlagsOptionalChain != 0 {
		return l.fail(node, "array.optional_call", "optional array method calls require managed callable properties")
	}
	if !l.standardArraySignature(node) {
		return l.fail(member, "array.method_dispatch", "array method access requires a standard Array declaration")
	}
	var result string
	name := member.Name().Text()
	switch name {
	case "map", "filter", "forEach", "find", "findIndex", "some", "every":
		result = l.arrayVisit(node, member, strings.ToUpper(name[:1])+name[1:])
	case "at":
		arguments := node.Arguments()
		if len(arguments) != 1 || arguments[0].Kind == ast.KindSpreadElement {
			return l.fail(node, "array.at_arguments", "Array.at requires one index")
		}
		receiver := l.arrayReceiver(member.Expression())
		index := l.arrayStage(arguments[0], l.scalarOperation("NumberProjection")+"("+l.scalarValue(arguments[0])+")")
		result = l.closuresOperation("ArrayAt") + "(" + receiver + ", " + index + ")"
	case "includes", "indexOf", "lastIndexOf":
		arguments := node.Arguments()
		if len(arguments) < 1 || len(arguments) > 2 || arguments[0].Kind == ast.KindSpreadElement || len(arguments) == 2 && arguments[1].Kind == ast.KindSpreadElement {
			return l.fail(node, "array.search_arguments", "Array search requires a value and an optional start index")
		}
		receiver := l.arrayReceiver(member.Expression())
		value := l.arrayStage(arguments[0], l.scalarValue(arguments[0]))
		name := member.Name().Text()
		from := "0.0"
		if len(arguments) == 2 {
			from = l.arrayStage(arguments[1], l.scalarOperation("NumberProjection")+"("+l.scalarValue(arguments[1])+")")
		} else if name == "lastIndexOf" {
			from = "cast(float64)" + l.closuresOperation("ArrayLength") + "(" + receiver + ")"
		}
		operands := "(" + receiver + ", " + value + ", " + from
		if name == "includes" {
			result = l.closuresOperation("ArrayIncludes") + operands + ")"
		} else {
			result = l.closuresOperation("ArrayIndexOf") + operands + ", " + strconv.FormatBool(name == "lastIndexOf") + ")"
		}
	case "slice":
		arguments := node.Arguments()
		if len(arguments) > 2 {
			return l.fail(node, "array.slice_arguments", "Array.slice accepts an optional start and end index")
		}
		receiver := l.arrayReceiver(member.Expression())
		indices := [2]string{l.scalarOperation("Undefined") + "()", l.scalarOperation("Undefined") + "()"}
		for i, argument := range arguments {
			if argument.Kind == ast.KindSpreadElement {
				return l.fail(argument, "array.slice_arguments", "Array.slice argument spreads require an iterator")
			}
			indices[i] = l.arrayStage(argument, l.scalarValue(argument))
		}
		result = l.closuresOperation("ArraySlice") + "(__ts_execution, " + receiver + ", " + indices[0] + ", " + indices[1] + ")"
	case "reverse":
		if len(node.Arguments()) != 0 {
			return l.fail(node, "array.reverse_arguments", "Array.reverse requires an empty argument list")
		}
		result = l.closuresOperation("ArrayReverse") + "(" + l.arrayReceiver(member.Expression()) + ")"
	case "push":
		receiver := l.arrayReceiver(member.Expression())
		arguments := node.Arguments()
		var call string
		if hasArraySpread(arguments) {
			items := l.arraySpreadLiteral(node, arguments)
			call = l.closuresOperation("ArrayPushIterable") + "(__ts_execution, " + receiver + ", " + items + ")"
		} else {
			values := make([]string, 0, len(arguments))
			for _, argument := range arguments {
				values = append(values, l.arrayStage(argument, l.scalarValue(argument)))
			}
			call = l.closuresOperation("ArrayPush") + "(__ts_execution, " + receiver + ", " + l.closureVector(node, values) + ")"
		}
		length := l.arrayStage(node, call)
		l.arrayThrowInvalidLength(node, length+" < 0")
		result = l.scalarOperation("Number") + "(cast(float64)" + length + ")"
	case "pop":
		if len(node.Arguments()) != 0 {
			return l.fail(node, "array.pop_arguments", "Array.pop requires an empty argument list")
		}
		result = l.closuresOperation("ArrayPop") + "(" + l.arrayReceiver(member.Expression()) + ")"
	case "concat":
		receiver := l.arrayReceiver(member.Expression())
		arguments := node.Arguments()
		if hasArraySpread(arguments) {
			items := l.arraySpreadLiteral(node, arguments)
			result = l.closuresOperation("ArrayConcatSpread") + "(__ts_execution, " + receiver + ", " + items + ")"
			break
		}
		values := make([]string, 0, len(arguments))
		for _, argument := range arguments {
			values = append(values, l.arrayStage(argument, l.scalarValue(argument)))
		}
		result = l.closuresOperation("ArrayConcat") + "(__ts_execution, " + receiver + ", " + l.closureVector(node, values) + ")"
	case "splice":
		arguments := node.Arguments()
		if hasArraySpread(arguments) {
			return l.fail(node, "array.splice_spread", "Array.splice argument spreads require an iterator")
		}
		receiver := l.arrayReceiver(member.Expression())
		if len(arguments) == 0 {
			result = l.closuresOperation("ArraySlice") + "(__ts_execution, " + receiver + ", " + l.scalarOperation("Undefined") + "(), " + l.scalarOperation("Undefined") + "())"
			break
		}
		start := l.arrayStage(arguments[0], l.scalarValue(arguments[0]))
		deleteCount := l.scalarOperation("Undefined") + "()"
		hasDeleteCount := "false"
		if len(arguments) > 1 {
			deleteCount = l.arrayStage(arguments[1], l.scalarValue(arguments[1]))
			hasDeleteCount = "true"
		}
		values := make([]string, 0, len(arguments))
		for index := 2; index < len(arguments); index++ {
			values = append(values, l.arrayStage(arguments[index], l.scalarValue(arguments[index])))
		}
		result = l.closuresOperation("ArraySplice") + "(__ts_execution, " + receiver + ", " + start + ", " + deleteCount + ", " + hasDeleteCount + ", " + l.closureVector(node, values) + ")"
	case "flat":
		arguments := node.Arguments()
		if len(arguments) > 1 || hasArraySpread(arguments) {
			return l.fail(node, "array.flat_arguments", "Array.flat accepts an optional depth")
		}
		receiver := l.arrayReceiver(member.Expression())
		depth := l.scalarOperation("Number") + "(1.0)"
		if len(arguments) == 1 {
			depth = l.arrayStage(arguments[0], l.scalarValue(arguments[0]))
		}
		result = l.closuresOperation("ArrayFlat") + "(__ts_execution, " + receiver + ", " + depth + ")"
	case "join":
		arguments := node.Arguments()
		if len(arguments) > 1 || hasArraySpread(arguments) {
			return l.fail(node, "array.join_arguments", "Array.join accepts an optional separator")
		}
		receiver := l.arrayReceiver(member.Expression())
		separator := l.closuresOperation("MakeString") + "(__ts_execution, " + quoteZiran(",") + ")"
		if len(arguments) == 1 {
			separator = l.arrayStage(arguments[0], l.scalarValue(arguments[0]))
		}
		result = l.closuresOperation("ArrayJoin") + "(__ts_execution, " + receiver + ", " + separator + ")"
	case "sort":
		arguments := node.Arguments()
		if len(arguments) > 1 || hasArraySpread(arguments) {
			return l.fail(node, "array.sort_arguments", "Array.sort accepts an optional comparator")
		}
		receiver := l.arrayReceiver(member.Expression())
		if len(arguments) == 1 && !l.functionValueType(l.check.GetTypeAtLocation(arguments[0])) {
			return l.fail(node, "array.sort_comparator", "Array.sort requires a comparator function")
		}
		if len(arguments) == 0 {
			result = l.closuresOperation("ArraySortDefault") + "(__ts_execution, " + receiver + ")"
			break
		}
		callback := l.arrayStage(arguments[0], l.closureFrameValue(arguments[0], l.closureArgumentValue(arguments[0])))
		staged := l.arrayStage(node, l.closuresOperation("ArraySortComparator")+"(__ts_execution, "+receiver+", "+callback+", "+l.scalarOperation("Undefined")+"(), "+l.closureCompletionPtr()+")")
		l.closurePending = append(l.closurePending, emittedLine{l.span(node), l.closureGuardText(node)})
		return staged
	case "reduce":
		arguments := node.Arguments()
		if len(arguments) < 1 || len(arguments) > 2 || hasArraySpread(arguments) {
			return l.fail(node, "array.reduce_arguments", "Array.reduce requires a callback and an optional initial value")
		}
		receiver := l.arrayReceiver(member.Expression())
		callback := l.arrayStage(arguments[0], l.closureFrameValue(arguments[0], l.closureArgumentValue(arguments[0])))
		initial := l.scalarOperation("Undefined") + "()"
		hasInitial := "false"
		if len(arguments) == 2 {
			initial = l.arrayStage(arguments[1], l.closureFrameValue(arguments[1], l.closureArgumentValue(arguments[1])))
			hasInitial = "true"
		}
		started := l.closureTemp("__ts_reduce_started")
		l.closurePending = append(l.closurePending,
			emittedLine{l.span(node), started + " := " + l.closuresOperation("ArrayReduceStart") + "(" + receiver + ", " + hasInitial + ")"},
			emittedLine{l.span(node), "if !" + started + " {"},
			emittedLine{l.span(node), "__ts_classes.ThrowError(__ts_execution, __ts_class_realm.intrinsics.typeErrorPrototype, " + l.site(node) + ", " + quoteZiran("Reduce of empty array with no initial value") + ", " + l.closureCompletionPtr() + ")"},
			emittedLine{l.span(node), l.closureGuardText(node)},
			emittedLine{l.span(node), "}"},
		)
		staged := l.arrayStage(node, l.closuresOperation("ArrayReduce")+"(__ts_execution, "+receiver+", "+callback+", "+l.scalarOperation("Undefined")+"(), "+initial+", "+hasInitial+", "+l.closureCompletionPtr()+")")
		l.closurePending = append(l.closurePending, emittedLine{l.span(node), l.closureGuardText(node)})
		return staged
	default:
		return l.fail(member, "array.method", "unsupported managed Array method "+member.Name().Text())
	}
	result = l.arrayStage(node, result)
	if l.closureArrayElements(l.check.GetTypeAtLocation(node)) != nil || l.valueTagged(l.check.GetTypeAtLocation(node)) {
		return l.closureFrameValue(node, result)
	}
	if keepTag {
		return result
	}
	return l.scalarProjection(node, result)
}
