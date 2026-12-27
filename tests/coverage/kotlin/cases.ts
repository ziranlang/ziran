// Associate each observable behavior only with the grammar it exercises.
export const cases = [
  [
    "entry",
    "kotlinFile topLevelObject declaration functionDeclaration functionBody block statements statement expression primaryExpression callSuffix valueArguments valueArgument literalConstant",
    "println(42)"
  ],
  [
    "binding",
    "propertyDeclaration variableDeclaration type typeReference userType simpleUserType simpleIdentifier",
    "val sleep: Int = 8\nprintln(sleep)"
  ],
  [
    "update",
    "assignment directlyAssignableExpression assignableExpression assignmentAndOperator",
    "var n = 0\nn = 3\nn += 7\nprintln(n)"
  ],
  ["sum", "additiveExpression additiveOperator", "println(9 - 4 + 8)"],
  [
    "product",
    "multiplicativeExpression multiplicativeOperator parenthesizedExpression",
    "println((6 * 5) % 7)"
  ],
  [
    "negative",
    "prefixUnaryExpression unaryPrefix prefixUnaryOperator",
    "val n = 7\nprintln(-n)"
  ],
  [
    "incr",
    "postfixUnaryExpression postfixUnarySuffix postfixUnaryOperator",
    "var n = 9\nn++\nprintln(n)"
  ],
  [
    "branch",
    "ifExpression comparison comparisonOperator controlStructureBody",
    "val n = 4\nprintln(if (n < 8) 2 else 3)"
  ],
  [
    "logic",
    "disjunction conjunction equality equalityOperator excl",
    "val n = 4\nprintln(!(n == 3) && n != 0 || n == 9)"
  ],
  [
    "loop",
    "loopStatement whileStatement",
    "var n = 0\nwhile (n < 3) { n += 1 }\nprintln(n)"
  ],
  ["repeat", "doWhileStatement", "var n = 3\ndo { n -= 1 } while (n > 0)\nprintln(n)"],
  [
    "range",
    "forStatement rangeExpression",
    "var s = 0\nfor (i in 1..5) { s += i }\nprintln(s)"
  ],
  [
    "function",
    "functionValueParameters functionValueParameter parameter jumpExpression",
    "println(twice(7))",
    "fun twice(x: Int): Int { return x * 2 }"
  ],
  ["text", "stringLiteral lineStringLiteral lineStringContent", 'println("sleep")'],
  ["template", "lineStringExpression", 'val n = 3\nprintln("value=${n + 1}")'],
  [
    "raw",
    "multiLineStringLiteral multiLineStringContent multiLineStringExpression",
    'val n = 3\nprintln("""raw ${n + 2}""")'
  ],
  [
    "nullable",
    "nullableType quest elvisExpression elvis",
    'val n: Int? = null\nprintln(n ?: 8)\nval x: Any? = n\nprintln(x is String?)\nprintln(x !is Int?)\nprintln(x is Any)\nval y: Any? = "hi"\nprintln(y is Any)\nprintln(y is String?)\nprintln(y !is Boolean?)'
  ],
  [
    "safe",
    "safeNav navigationSuffix memberAccessOperator",
    "val s: String? = null\nprintln(s?.length ?: 7)\nval empty: String? = \"\"\nprintln(empty?.length ?: 7)"
  ],
  [
    "choice",
    "whenSubject whenExpression whenEntry whenCondition",
    "val n = 7\nprintln(when (n) { 7 -> 4\nelse -> 9 })"
  ],
  [
    "inside",
    "infixOperation inOperator",
    "val n = 3\nprintln(n in 1..4)\nprintln(n !in 4..9 && n !in 0..<3)\nprintln(n !in 3..4)"
  ],
  [
    "test",
    "isOperator typeTest",
    "val n: Any = 3\nprintln(n !is String)\nprintln(n !is Int)\nprintln(when (n) { !is Int -> 2\nis Int -> 1\nelse -> 0 })"
  ],
  [
    "cast",
    "asExpression asOperator",
    'val n: Any = 3\nprintln((n as Int) + 2)\nprintln((n as? Int) ?: 7)\nprintln((n as? String) ?: "miss")\nprintln((read() as? String)?.length ?: -1)\nprintln(calls)',
    'var calls = 0\nfun read(): Any { calls += 1; return "night" }'
  ],
  ["index", "indexingSuffix", 'val s = "night"\nprintln(s[2])'],
  [
    "class",
    "classDeclaration primaryConstructor classParameters classParameter classBody classMemberDeclarations classMemberDeclaration thisExpression",
    "println(Hour(3).next())",
    "class Hour(val n: Int) { fun next(): Int = this.n + 1 }"
  ],
  [
    "visibility",
    "modifiers modifier visibilityModifier",
    "println(hour())",
    "private fun hour(): Int = 7"
  ],
  [
    "generic",
    "typeParameters typeParameter typeArguments typeProjection",
    "println(identity<Int>(4))",
    "fun <T> identity(x: T): T = x"
  ],
  [
    "lambda",
    "functionLiteral lambdaLiteral lambdaParameters lambdaParameter functionType functionTypeParameters",
    "val add: (Int) -> Int = { x -> x + 1 }\nprintln(add(4))"
  ],
  ["semicolon", "semi semis", "val x = 3; println(x);"],
  ["infix", "infixFunctionCall", "println(3 shl 2)"],
  [
    "enum",
    "enumClassBody enumEntries enumEntry classModifier",
    "println(Phase.Deep.ordinal)",
    "enum class Phase { Light, Deep }"
  ],
  [
    "object",
    "objectDeclaration",
    "println(Clock.hour)",
    "object Clock { val hour = 7 }"
  ],
  ["getter", "getter", "println(hour)", "val hour: Int get() = 9"],
  ["alias", "typeAlias", "val h: Hour = 9\nprintln(h)", "typealias Hour = Int"],
  [
    "extension",
    "receiverType",
    "println(7.twice())",
    "fun Int.twice(): Int = this * 2"
  ],
  ["escaped", "simpleIdentifier", "val `when` = 4\nprintln(`when`)"],
  [
    "loopLabel",
    "label",
    "var n = 0\nouter@ while (n < 5) {\n n += 1\n while (n < 4) {\n  if (n == 1) continue@outer\n  break@outer\n }\n n += 10\n}\nprintln(n)"
  ]
];
