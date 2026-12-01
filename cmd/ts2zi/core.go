package main

import (
	"fmt"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
)

type coreState struct {
	inits   int
	pending string
	labels  map[string]int
}

func (l *lowerer) coreDeclaration(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindFunctionDeclaration:
		return node.AsFunctionDeclaration().Body == nil
	}
	return false
}

func (l *lowerer) moduleStatement(node *ast.Node) {
	index := l.core.inits
	l.core.inits++
	name := fmt.Sprintf("__ts_init_%d", index)
	l.startLocalBindings()
	l.line(node, name+" :: () -> s32 {")
	l.statement(node)
	l.line(node, "return 0")
	l.line(node, "}")
	l.line(node, fmt.Sprintf("__ts_run_%d: s32 = %s();", index, name))
}

func (l *lowerer) nativeFinally(node *ast.Node) {
	if l.globals == "" {
		l.unsupported(node, "try_statement")
		return
	}
	statement := node.AsTryStatement()
	if statement.CatchClause != nil || statement.FinallyBlock == nil {
		l.fail(node, "native.try_catch", "native cleanup requires try and finally without catch")
		return
	}
	var abrupt *ast.Node
	var visit func(*ast.Node) bool
	visit = func(child *ast.Node) bool {
		if ast.IsFunctionLike(child) {
			return false
		}
		switch child.Kind {
		case ast.KindReturnStatement, ast.KindThrowStatement, ast.KindBreakStatement, ast.KindContinueStatement:
			abrupt = child
			return true
		}
		return child.ForEachChild(visit)
	}
	if visit(statement.FinallyBlock) {
		l.fail(abrupt, "native.finally_completion", "native cleanup requires a finally block without an abrupt completion")
		return
	}
	l.line(node, "{")
	l.line(statement.FinallyBlock, "defer {")
	l.blockContents(statement.FinallyBlock)
	l.line(statement.FinallyBlock, "}")
	l.statement(statement.TryBlock)
	l.line(node, "}")
}

func (l *lowerer) coreStatement(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindFunctionDeclaration:
		if node.AsFunctionDeclaration().Body == nil {
			return true
		}
		prior := l.used
		l.function(node)
		l.used = prior
		return true
	case ast.KindDoStatement:
		s := node.AsDoStatement()
		label := l.core.pending
		exit := "break"
		if label != "" {
			exit += " " + label
		}
		l.line(node, "while "+l.loopLabel()+"true {")
		step := loopStep{text: "if !(" + l.condition(s.Expression) + ") { " + exit + " }"}
		l.loopBody(s.Statement, step)
		l.emitLoopStep(step, node)
		l.line(node, "}")
		return true
	case ast.KindLabeledStatement:
		s := node.AsLabeledStatement()
		switch s.Statement.Kind {
		case ast.KindForStatement, ast.KindWhileStatement, ast.KindDoStatement, ast.KindForOfStatement:
			l.core.pending = l.name(s.Label)
			l.statement(s.Statement)
		default:
			if hasLooseJump(s.Statement) {
				l.unsupported(node, "labeled_statement")
				return true
			}
			l.core.pending = l.name(s.Label)
			l.line(node, "while "+l.loopLabel()+"true {")
			l.loopBody(s.Statement, loopStep{})
			l.line(node, "break")
			l.line(node, "}")
		}
		return true
	}
	return false
}

func (l *lowerer) loopLabel() string {
	name := l.core.pending
	if name == "" {
		return ""
	}
	l.core.pending = ""
	if l.core.labels == nil {
		l.core.labels = make(map[string]int)
	}
	l.core.labels[name] = len(l.steps)
	return name + " := "
}

func (l *lowerer) labeledControl(node *ast.Node) {
	name := l.name(node.Label())
	index, ok := l.core.labels[name]
	if !ok {
		l.fail(node, "lower.label", "unknown loop label "+name)
		return
	}
	if node.Kind == ast.KindBreakStatement {
		l.line(node, "break "+name)
		return
	}
	l.emitLoopStep(l.steps[index], node)
	l.line(node, "continue "+name)
}

func (l *lowerer) uninitializedBinding(decl *ast.Node, global bool) {
	name := l.declaredName(decl.Name())
	if !global {
		name = l.binding(decl.Name())
	}
	var typ string
	if decl.Type() != nil {
		typ = l.typeNode(decl.Type())
	} else {
		typ = l.resolvedType(decl, l.check.GetTypeAtLocation(decl.Name()))
	}
	end := ""
	if global {
		end = ";"
	}
	l.line(decl, name+": "+typ+end)
}

func (l *lowerer) startGeneric(node *ast.Node) {
	l.startModification(node)
}

func (l *lowerer) recordMember(member *ast.Node) bool {
	switch member.Kind {
	case ast.KindPropertySignature:
		return member.Type() != nil
	case ast.KindMethodSignature:
		return member.Name().Kind == ast.KindIdentifier && len(member.TypeParameters()) == 0
	}
	return false
}

func (l *lowerer) memberType(member *ast.Node) string {
	if member.Kind == ast.KindMethodSignature {
		return l.procedureType(member)
	}
	return l.typeNode(member.Type())
}

func (l *lowerer) discardedValue(node *ast.Node) bool {
	switch node.Kind {
	case ast.KindStringLiteral, ast.KindNoSubstitutionTemplateLiteral, ast.KindNumericLiteral, ast.KindTrueKeyword, ast.KindFalseKeyword:
		return true
	}
	return false
}

func hasLooseJump(node *ast.Node) bool {
	loose := false
	var visit func(n *ast.Node, inLoop, inSwitch bool)
	visit = func(n *ast.Node, inLoop, inSwitch bool) {
		switch n.Kind {
		case ast.KindBreakStatement:
			if n.Label() == nil && !inLoop && !inSwitch {
				loose = true
			}
		case ast.KindContinueStatement:
			if n.Label() == nil && !inLoop {
				loose = true
			}
		case ast.KindFunctionDeclaration, ast.KindFunctionExpression, ast.KindArrowFunction:
			return
		}
		loop := inLoop || n.Kind == ast.KindForStatement || n.Kind == ast.KindWhileStatement || n.Kind == ast.KindDoStatement || n.Kind == ast.KindForOfStatement || n.Kind == ast.KindForInStatement
		sw := inSwitch || n.Kind == ast.KindSwitchStatement
		n.ForEachChild(func(child *ast.Node) bool {
			visit(child, loop, sw)
			return false
		})
	}
	visit(node, false, false)
	return loose
}

func (l *lowerer) varScope(list *ast.Node) bool {
	if list.Flags&(ast.NodeFlagsLet|ast.NodeFlagsConst) != 0 {
		return true
	}
	statement := list.Parent
	if statement.Kind != ast.KindVariableStatement {
		l.fail(list, "lower.var_scope", "var declarations in loop headers need function-scoped storage")
		return false
	}
	owner := statement.Parent
	if owner.Kind != ast.KindSourceFile && !(owner.Kind == ast.KindBlock && ast.IsFunctionLike(owner.Parent)) {
		l.fail(list, "lower.var_scope", "var declarations in nested blocks need function-scoped storage")
		return false
	}
	for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
		symbol := l.check.GetSymbolAtLocation(decl.Name())
		if symbol != nil && len(symbol.Declarations()) != 1 {
			l.fail(decl, "lower.var_scope", "redeclared var bindings need function-scoped storage")
			return false
		}
	}
	return true
}

func (l *lowerer) callableRecord(node *ast.Node) bool {
	decl := node.AsInterfaceDeclaration()
	if decl.Members == nil || len(decl.Members.Nodes) != 1 || decl.Members.Nodes[0].Kind != ast.KindCallSignature {
		return false
	}
	signature := decl.Members.Nodes[0]
	if decl.TypeParameters != nil || len(signature.TypeParameters()) != 0 {
		return false
	}
	l.line(node, l.declaredName(node.Name())+" :: "+l.procedureType(signature)+";")
	return true
}
