package main

import (
	"fmt"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
)

type classPlan struct {
	node        *ast.Node
	name        string
	heritage    *ast.Node
	fields      []*ast.Node
	initializer *closurePlan
	constructor *closurePlan
	methods     []*closurePlan
}

const classIntrinsics = "*__ts_class_realm.intrinsics"

func containsClass(node *ast.Node) bool {
	return node.Kind == ast.KindClassDeclaration || node.Kind == ast.KindClassExpression || node.ForEachChild(containsClass)
}

func (l *lowerer) analyzeClasses() {
	var visit func(*ast.Node) bool
	visit = func(node *ast.Node) bool {
		if node.Kind == ast.KindClassDeclaration || node.Kind == ast.KindClassExpression {
			if l.nativeText || !l.closureEntryModule() {
				l.fail(node, "class.execution", "classes require an entry in the managed TypeScript module")
				return true
			}
			if node.Kind == ast.KindClassDeclaration && (node.Parent.Kind != ast.KindSourceFile || node.Name() == nil || ast.GetCombinedModifierFlags(node)&ast.ModifierFlagsExport != 0) {
				l.fail(node, "class.binding", "class declarations require an unexported module-level binding")
				return true
			}
			if node.Kind == ast.KindClassExpression && node.Name() != nil {
				l.fail(node.Name(), "class.expression_name", "named class expressions require a lexical class binding")
				return true
			}
			if len(node.TypeParameters()) != 0 || node.Modifiers() != nil {
				l.fail(node, "class.definition", "class modifiers and generics require class definition lowering")
				return true
			}
			plan := &classPlan{node: node, name: fmt.Sprintf("__ts_construct_%d", len(l.classes))}
			for _, member := range node.Members() {
				if member.Kind == ast.KindConstructor {
					if !l.checkClassConstructor(member) {
						return true
					}
					plan.constructor = l.closurePlans[member]
					plan.constructor.classConstructor = plan
					continue
				}
				if member.Kind == ast.KindMethodDeclaration {
					if !l.checkClassMethod(member) {
						return true
					}
					method := l.closurePlans[member]
					method.classMethod = plan
					plan.methods = append(plan.methods, method)
					continue
				}
				if !l.checkClassField(member) {
					return true
				}
				plan.fields = append(plan.fields, member)
			}
			if len(plan.fields) != 0 {
				plan.initializer = l.closureScopes[plan.fields[0]].plan
				plan.initializer.classFields = plan
			}
			var clauses *ast.HeritageClauseList
			if node.Kind == ast.KindClassDeclaration {
				clauses = node.AsClassDeclaration().HeritageClauses
			} else {
				clauses = node.AsClassExpression().HeritageClauses
			}
			if clauses != nil {
				for _, clause := range clauses.Nodes {
					heritage := clause.AsHeritageClause()
					if heritage.Token != ast.KindExtendsKeyword {
						l.fail(clause, "class.implements", "implements requires class member lowering")
						return true
					}
					plan.heritage = heritage.Types.Nodes[0].AsExpressionWithTypeArguments().Expression
				}
			}
			if l.classPlans == nil {
				l.classPlans = make(map[*ast.Node]*classPlan)
			}
			l.classes = append(l.classes, plan)
			l.classPlans[node] = plan
			l.closureValues = true
			if node.Kind == ast.KindClassDeclaration {
				symbol := l.check.GetSymbolOfDeclaration(node)
				index := l.closureRootCount
				l.closureRootCount++
				l.capturedSymbols[symbol] = &bindingCell{cell: true, root: true, rootIndex: index, variable: fmt.Sprintf("__ts_roots.c%d", index)}
			}
		}
		return node.ForEachChild(visit)
	}
	visit(l.file.AsNode())
}

func (l *lowerer) checkClassConstructor(node *ast.Node) bool {
	allowed := ast.ModifierFlagsPublic | ast.ModifierFlagsProtected | ast.ModifierFlagsPrivate
	if node.Body() == nil || ast.GetCombinedModifierFlags(node)&^allowed != 0 || ast.HasDecorators(node) {
		l.fail(node, "class.constructor_declaration", "expected a constructor implementation without overloads or decorators")
		return false
	}
	return l.checkClassParameters(node, "class.constructor_parameter")
}

func (l *lowerer) checkClassMethod(node *ast.Node) bool {
	allowed := ast.ModifierFlagsPublic | ast.ModifierFlagsProtected | ast.ModifierFlagsPrivate | ast.ModifierFlagsStatic | ast.ModifierFlagsOverride
	if node.Name().Kind != ast.KindIdentifier || node.Body() == nil || len(node.TypeParameters()) != 0 ||
		node.AsMethodDeclaration().AsteriskToken != nil || ast.GetCombinedModifierFlags(node)&^allowed != 0 || ast.HasDecorators(node) {
		l.fail(node, "class.method_declaration", "expected a named synchronous class method without overloads, generics or decorators")
		return false
	}
	return l.checkClassParameters(node, "class.method_parameter")
}

func (l *lowerer) checkClassParameters(node *ast.Node, code string) bool {
	for _, parameter := range node.Parameters() {
		declaration := parameter.AsParameterDeclaration()
		if declaration.Name().Kind != ast.KindIdentifier || declaration.Name().Text() == "this" || declaration.Initializer != nil ||
			declaration.QuestionToken != nil || declaration.DotDotDotToken != nil || parameter.Modifiers() != nil {
			l.fail(parameter, code, "class parameters require ordinary named bindings")
			return false
		}
	}
	return true
}

func (l *lowerer) checkClassField(node *ast.Node) bool {
	allowed := ast.ModifierFlagsPublic | ast.ModifierFlagsReadonly | ast.ModifierFlagsOverride
	if node.Kind != ast.KindPropertyDeclaration {
		l.fail(node, "class.element", "expected a field, constructor or ordinary method")
		return false
	}
	if node.Name().Kind != ast.KindIdentifier && node.Name().Kind != ast.KindPrivateIdentifier {
		l.fail(node.Name(), "class.field_name", "class field names require an identifier or private identifier")
		return false
	}
	if ast.GetCombinedModifierFlags(node)&^allowed != 0 || ast.HasDecorators(node) {
		l.fail(node, "class.field_declaration", "expected an instance field without decorators")
		return false
	}
	return true
}

func (l *lowerer) classMember(node *ast.Node) bool {
	for node.Kind == ast.KindParenthesizedExpression {
		node = node.Expression()
	}
	if node.Kind != ast.KindPropertyAccessExpression {
		return false
	}
	receiver := node.Expression()
	if receiver.Kind == ast.KindSuperKeyword || node.Name().Kind == ast.KindPrivateIdentifier {
		return true
	}
	if !(receiver.Kind == ast.KindThisKeyword && (l.activeClassConstructor() != nil || l.activeClassReceiverEntry())) &&
		!l.classValueType(l.check.GetTypeAtLocation(receiver)) {
		return false
	}
	symbol := l.check.GetSymbolAtLocation(node.Name())
	if symbol == nil {
		return false
	}
	for _, decl := range symbol.Declarations() {
		if (decl.Kind == ast.KindPropertyDeclaration || decl.Kind == ast.KindMethodDeclaration) && l.classPlans[decl.Parent] != nil {
			return true
		}
	}
	return false
}

func (l *lowerer) classMemberReference(node *ast.Node) closureDispatch {
	if node.Flags&ast.NodeFlagsOptionalChain != 0 {
		l.fail(node, "class.optional_member", "optional chaining on a class member requires optional dispatch")
		return closureDispatch{}
	}
	if node.Name().Kind == ast.KindPrivateIdentifier {
		field := l.classPrivateField(node.Name())
		if l.err != nil {
			return closureDispatch{}
		}
		receiver := l.stageClassValue(node.Expression(), l.expressionWithTag(node.Expression(), true))
		callee := l.stageClassOperation(node, l.classPrivateOperation(node, "ReadPrivate", receiver, field, ""), true)
		return closureDispatch{callee: callee, receiver: receiver}
	}
	location := l.stringLiteral(node.Name()) + ", " + classIntrinsics + ", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"
	if node.Expression().Kind == ast.KindSuperKeyword {
		if !l.activeClassReceiverEntry() {
			l.fail(node, "class.super_property", "super property access requires an active method or field initializer")
			return closureDispatch{}
		}
		callee := l.stageClassOperation(node, "__ts_classes.ReadSuperProperty(__ts_execution, frame, "+location, true)
		return closureDispatch{callee: callee, receiver: "frame.receiver"}
	}
	receiver := l.stageClassValue(node.Expression(), l.expressionWithTag(node.Expression(), true))
	callee := l.stageClassOperation(node, "__ts_classes.ReadProperty(__ts_execution, "+receiver+", "+location, true)
	return closureDispatch{callee: callee, receiver: receiver}
}

func (l *lowerer) classMemberWrite(left, right *ast.Node) string {
	if left.Expression().Kind == ast.KindSuperKeyword {
		return l.fail(left, "class.super_assignment", "super property assignment requires a receiver-aware property write")
	}
	receiver := l.stageClassValue(left.Expression(), l.expressionWithTag(left.Expression(), true))
	value := l.stageClassValue(right, l.closureArgumentValue(right))
	if left.Name().Kind == ast.KindPrivateIdentifier {
		field := l.classPrivateField(left.Name())
		if l.err != nil {
			return ""
		}
		return "unused " + l.stageClassOperation(left, l.classPrivateOperation(left, "WritePrivate", receiver, field, ", "+value), false)
	}
	key := l.stringLiteral(left.Name())
	location := classIntrinsics + ", " + l.site(left) + ", " + l.closureCompletionPtr() + ")"
	operation := "__ts_classes.WriteProperty(__ts_execution, " + receiver + ", " + key + ", " + value + ", " + location
	return "unused " + l.stageClassOperation(left, operation, false)
}

func (l *lowerer) classPrivateField(name *ast.Node) string {
	entry := l.closureEntry
	var owner *classPlan
	state := "frame.callee.classOwner"
	if entry != nil {
		switch {
		case entry.classConstructor != nil:
			owner = entry.classConstructor
			state = "frame.callee.environment"
		case entry.classMethod != nil:
			owner = entry.classMethod
		case entry.classFields != nil:
			owner = entry.classFields
		}
	}
	symbol := l.check.GetSymbolAtLocation(name)
	if owner != nil && symbol != nil {
		for index, field := range owner.fields {
			if l.check.GetSymbolOfDeclaration(field) == symbol {
				return fmt.Sprintf("cast(*__ts_classes.ClassState)%s, %d", state, index)
			}
		}
	}
	return l.fail(name, "class.private_context", "private field access requires the declaring class's execution context")
}

func (l *lowerer) classPrivateOperation(node *ast.Node, operation, receiver, field, value string) string {
	return "__ts_classes." + operation + "(__ts_execution, *__ts_class_realm, " + receiver + ", " + field + value + ", " +
		l.site(node) + ", " + l.closureCompletionPtr() + ")"
}

func (l *lowerer) classPropertyPresence(node, name, receiver *ast.Node) string {
	if !dataKeyType(l.check.GetTypeAtLocation(name)) {
		return l.fail(name, "class.property_key", "class property presence requires a checked string-literal key without a built-in prototype member")
	}
	key := l.stageClassValue(name, l.closureArgumentValue(name))
	value := l.stageClassValue(receiver, l.closureArgumentValue(receiver))
	operation := "__ts_classes.HasProperty(__ts_execution, " + value + ", " + l.scalarOperation("StringRef") + "(" + key + "), " +
		classIntrinsics + ", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"
	return l.stageClassOperation(node, operation, false)
}

func (l *lowerer) classPrivatePresence(node, name, receiver *ast.Node) string {
	field := l.classPrivateField(name)
	if l.err != nil {
		return ""
	}
	value := l.stageClassValue(receiver, l.closureArgumentValue(receiver))
	return l.stageClassOperation(node, l.classPrivateOperation(node, "ContainsPrivate", value, field, ""), false)
}

func (l *lowerer) classValueType(typ *checker.Type) bool {
	if len(l.classes) == 0 || typ == nil || typ.Symbol() == nil {
		return false
	}
	for _, decl := range typ.Symbol().Declarations() {
		if l.classPlans[decl] != nil {
			return true
		}
	}
	return false
}

func (l *lowerer) classNeedsStatements(node *ast.Node) bool {
	if len(l.classes) == 0 || node == nil {
		return false
	}
	return l.classOperation(node) || node.ForEachChild(l.classNeedsStatements)
}

func (l *lowerer) classOperation(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindClassExpression, ast.KindNewExpression, ast.KindThisKeyword, ast.KindSuperKeyword:
		return true
	case ast.KindPropertyAccessExpression:
		if l.classMember(node) {
			return true
		}
	case ast.KindBinaryExpression:
		binary := node.AsBinaryExpression()
		switch binary.OperatorToken.Kind {
		case ast.KindInKeyword:
			if binary.Left.Kind == ast.KindPrivateIdentifier || l.classValueType(l.check.GetTypeAtLocation(binary.Right)) {
				return true
			}
		case ast.KindInstanceOfKeyword:
			if l.classValueType(l.check.GetTypeAtLocation(binary.Right)) {
				return true
			}
		case ast.KindEqualsEqualsEqualsToken, ast.KindExclamationEqualsEqualsToken:
			if l.classValueType(l.check.GetTypeAtLocation(binary.Left)) || l.classValueType(l.check.GetTypeAtLocation(binary.Right)) {
				return true
			}
		}
	}
	return false
}

func (l *lowerer) classBooleanChain(node, left, right *ast.Node, conjunction bool) string {
	name := l.closureTemp("__ts_class_boolean")
	l.line(left, name+" := "+l.condition(left))
	condition := name
	if !conjunction {
		condition = "!" + condition
	}
	l.line(node, "if "+condition+" {")
	l.line(right, name+" = "+l.condition(right))
	l.line(node, "}")
	return name
}

func (l *lowerer) classIdentityComparison(left, right *ast.Node, negate bool) string {
	first := l.stageClassValue(left, l.closureArgumentValue(left))
	second := l.stageClassValue(right, l.closureArgumentValue(right))
	value := l.scalarOperation("ScalarEqual") + "(" + first + ", " + second + ")"
	if negate {
		return "(!" + value + ")"
	}
	return value
}

func (l *lowerer) needsClassRealm() bool {
	return len(l.classes) > 0 || l.numericArrays || l.moduleLexicalCells
}

func (l *lowerer) emitClassEntries() {
	if !l.needsClassRealm() {
		return
	}
	span := l.span(l.file.AsNode())
	entrySignature := " :: (context: *__ts_values.Context, frame: *__ts_values.CallFrame, output: *__ts_values.Completion) {"
	var lines []emittedLine
	add := func(text string) { lines = append(lines, emittedLine{span, text}) }
	add("#scope_file")
	add("__ts_class_realm: __ts_classes.ClassRealm;")
	if len(l.classes) == 0 {
		l.writeAliasBlock(lines)
		return
	}
	add("__ts_call_class" + entrySignature)
	add("unused frame")
	add("__ts_classes.CallClass(context, " + classIntrinsics + ", .{}, output)")
	add("}")
	for _, plan := range l.classes {
		for _, method := range plan.methods {
			l.beginClosureEntry(method, method.entry, false)
		}
		span = l.span(plan.node)
		if plan.initializer != nil {
			l.beginClosureEntry(plan.initializer, plan.initializer.entry, false)
		}
		if plan.constructor != nil {
			l.beginClosureEntry(plan.constructor, plan.name, false)
			continue
		}
		add(plan.name + entrySignature)
		if plan.heritage == nil {
			add("state := cast(*__ts_classes.ClassState)frame.callee.environment")
			add("receiver := __ts_classes.AllocateReceiver(context, state, frame.newTarget, __ts_class_realm.intrinsics.objectPrototype)")
			add("output.kind = .Normal")
		} else {
			add("receiver := __ts_classes.ConstructSuper(context, frame, frame.arguments, frame.argumentCount, " + classIntrinsics + ", " + l.site(plan.heritage) + ", output)")
			add("if output.kind != .Normal { return }")
		}
		if plan.initializer != nil {
			add("__ts_classes.InitializeInstance(context, frame, receiver, output)")
			add("if output.kind != .Normal { return }")
		}
		add("output.value = receiver")
		add("}")
	}
	l.writeAliasBlock(lines)
}

func (l *lowerer) emitInstanceFields(plan *classPlan) {
	for _, field := range plan.fields {
		value := l.scalarOperation("Undefined") + "()"
		if initializer := field.AsPropertyDeclaration().Initializer; initializer != nil {
			value = l.closureArgumentValue(initializer)
		}
		if field.Name().Kind == ast.KindPrivateIdentifier {
			place := l.classPrivateField(field.Name())
			l.line(field, l.classPrivateOperation(field, "DefinePrivate", "frame.receiver", place, ", "+value))
			l.guardLine(field)
			continue
		}
		l.line(field, "__ts_objects.SetRecordField(__ts_execution, frame.receiver, "+l.stringLiteral(field.Name())+", "+value+")")
	}
}

func (l *lowerer) activeClassConstructor() *classPlan {
	if l.closureEntry == nil {
		return nil
	}
	return l.closureEntry.classConstructor
}

func (l *lowerer) activeClassReceiverEntry() bool {
	return l.closureEntry != nil && (l.closureEntry.classMethod != nil || l.closureEntry.classFields != nil)
}

func (l *lowerer) emitClassConstructorStart(plan *classPlan) {
	node := plan.constructor.node
	if plan.heritage == nil || len(plan.constructor.fields) != 0 {
		l.line(node, "__ts_class_state := cast(*__ts_classes.ClassState)frame.callee.environment")
	}
	if len(plan.constructor.fields) != 0 {
		l.line(node, "__ts_env := cast(*"+plan.constructor.env+")__ts_class_state.lexical")
	}
	if plan.heritage != nil {
		l.line(node, "__ts_receiver: __ts_classes.ConstructorReceiver")
		return
	}
	value := "__ts_classes.AllocateReceiver(__ts_execution, __ts_class_state, frame.newTarget, __ts_class_realm.intrinsics.objectPrototype)"
	l.line(node, "__ts_receiver := "+l.closureFrameValue(node, value))
	if plan.initializer != nil {
		l.line(node, "__ts_classes.InitializeInstance(__ts_execution, frame, __ts_receiver, output)")
		l.guardLine(node)
	}
}

func (l *lowerer) finishClassConstructor(node *ast.Node, plan *classPlan) {
	if plan.heritage == nil {
		l.line(node, "__ts_classes.FinishBaseConstructor(__ts_receiver, output)")
		return
	}
	l.line(node, "__ts_classes.FinishDerivedConstructor(__ts_execution, *__ts_receiver, "+
		classIntrinsics+", "+l.site(node)+", output)")
}

func (l *lowerer) classThis(node *ast.Node) string {
	if l.activeClassReceiverEntry() {
		return "frame.receiver"
	}
	plan := l.activeClassConstructor()
	if plan == nil {
		return l.fail(node, "class.this_context", "this requires a supported class receiver")
	}
	if plan.heritage == nil {
		return "__ts_receiver"
	}
	operation := "__ts_classes.ReadReceiver(__ts_execution, *__ts_receiver, " + classIntrinsics + ", " + l.site(node) + ", output)"
	return l.stageClassOperation(node, operation, false)
}

func (l *lowerer) classSuperCall(node *ast.Node) string {
	plan := l.activeClassConstructor()
	if plan == nil || plan.heritage == nil {
		return l.fail(node, "class.super_context", "super() requires the active derived constructor")
	}
	arguments := l.classArguments(node, node.Arguments())
	location := classIntrinsics + ", " + l.site(node) + ", output)"
	operation := "__ts_classes.ConstructSuper(__ts_execution, frame, " + arguments + ", " + location
	receiver := l.stageClassOperation(node, operation, true)
	l.closurePending = append(l.closurePending,
		emittedLine{l.span(node), "unused __ts_classes.BindReceiver(__ts_execution, *__ts_receiver, " + receiver + ", " + location},
		emittedLine{l.span(node), l.closureGuardText(node)},
	)
	if plan.initializer != nil {
		l.closurePending = append(l.closurePending,
			emittedLine{l.span(node), "__ts_classes.InitializeInstance(__ts_execution, frame, " + receiver + ", output)"},
			emittedLine{l.span(node), l.closureGuardText(node)},
		)
	}
	return receiver
}

func (l *lowerer) classDeclaration(node *ast.Node) {
	value := l.classEvaluation(node)
	binding := l.capturedBinding(l.check.GetSymbolOfDeclaration(node))
	if binding != nil {
		l.line(node, l.closuresOperation("CellInitialize")+"("+binding.variable+", "+value+")")
	}
}

func (l *lowerer) classEvaluation(node *ast.Node) string {
	plan := l.classPlans[node]
	if plan == nil {
		return l.unsupported(node, "class_evaluation")
	}
	heritage := l.scalarOperation("Undefined") + "()"
	if plan.heritage != nil {
		if !l.classValueType(l.check.GetTypeAtLocation(plan.heritage)) && plan.heritage.Kind != ast.KindNullKeyword {
			return l.fail(plan.heritage, "class.heritage", "heritage requires a managed class constructor or null")
		}
		heritage = l.stageClassValue(plan.heritage, l.expressionWithTag(plan.heritage, true))
	}
	environment := "null"
	if plan.constructor != nil && len(plan.constructor.fields) != 0 {
		environment = "cast(*void)" + l.closureEnvironment(plan.constructor)
	}
	operation := "__ts_classes.CreateClass(__ts_execution, __ts_class_realm.layout, " +
		fmt.Sprint(plan.heritage != nil) + ", " + heritage + ", " + classIntrinsics + ", " + environment + ", __ts_call_class, " + plan.name +
		", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"
	value := l.stageClassOperation(node, operation, true)
	for _, method := range plan.methods {
		environment := "null"
		if len(method.fields) != 0 {
			environment = "cast(*void)" + l.closureEnvironment(method)
		}
		isStatic := ast.GetCombinedModifierFlags(method.node)&ast.ModifierFlagsStatic != 0
		install := "__ts_classes.InstallMethod(__ts_execution, " + value + ", " + fmt.Sprint(isStatic) + ", " +
			l.stringLiteral(method.node.Name()) + ", " + method.entry + ", " + environment + ", " + classIntrinsics + ")"
		l.closurePending = append(l.closurePending, emittedLine{l.span(method.node), install})
	}
	if initializer := plan.initializer; initializer != nil {
		environment := "null"
		if len(initializer.fields) != 0 {
			environment = "cast(*void)" + l.closureEnvironment(initializer)
		}
		install := "__ts_classes.InstallInstanceInitializer(__ts_execution, " + value + ", " + initializer.entry + ", " + environment + ")"
		l.closurePending = append(l.closurePending, emittedLine{l.span(initializer.node), install})
	}
	return value
}

func (l *lowerer) stageClassValue(node *ast.Node, value string) string {
	name := l.closureTemp("__ts_class_value")
	l.closurePending = append(l.closurePending, emittedLine{l.span(node), name + " := " + l.closureFrameValue(node, value)})
	return name
}

func (l *lowerer) stageClassOperation(node *ast.Node, operation string, rooted bool) string {
	name := l.closureTemp("__ts_class_result")
	l.closurePending = append(l.closurePending,
		emittedLine{l.span(node), name + " := " + operation},
		emittedLine{l.span(node), l.closureGuardText(node)},
	)
	if rooted {
		l.closurePending = append(l.closurePending, emittedLine{l.span(node), "unused " + l.closureFrameValue(node, name)})
	}
	return name
}

func (l *lowerer) constructClass(node *ast.Node) string {
	call := node.AsNewExpression()
	if !l.classValueType(l.check.GetTypeAtLocation(call.Expression)) {
		return l.fail(node, "class.constructor", "new requires a managed class constructor")
	}
	callee := l.stageClassValue(call.Expression, l.expressionWithTag(call.Expression, true))
	arguments := l.classArguments(node, node.Arguments())
	operation := "__ts_classes.Construct(__ts_execution, " + callee + ", " + arguments + ", " +
		classIntrinsics + ", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"
	return l.stageClassOperation(node, operation, true)
}

func (l *lowerer) classArguments(node *ast.Node, arguments []*ast.Node) string {
	staged := make([]string, 0, len(arguments))
	for _, argument := range arguments {
		if argument.Kind == ast.KindSpreadElement {
			return l.unsupported(argument, "constructor_spread")
		}
		staged = append(staged, l.stageClassValue(argument, l.closureArgumentValue(argument)))
	}
	return l.closureVector(node, staged)
}

func (l *lowerer) classInstanceOf(node, left, right *ast.Node) string {
	receiver := l.stageClassValue(left, l.closureArgumentValue(left))
	callee := l.stageClassValue(right, l.expressionWithTag(right, true))
	operation := "__ts_classes.OrdinaryClassInstanceOf(__ts_execution, " + receiver + ", " + callee + ", " +
		classIntrinsics + ", " + l.site(node) + ", " + l.closureCompletionPtr() + ")"
	return l.stageClassOperation(node, operation, false)
}
