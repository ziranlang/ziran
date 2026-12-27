export const remaining = [
  [
    "script",
    "script shebangLine",
    "#!/usr/bin/env kotlin\nval hours = 7\nprintln(hours * 60)"
  ],
  [
    "headers",
    "packageHeader importList importHeader importAlias identifier",
    "say(41 + 1)",
    "package clock.demo\nimport kotlin.io.println as say"
  ],
  [
    "annotations",
    "fileAnnotation annotation singleAnnotation multiAnnotation unescapedAnnotation collectionLiteral",
    "println(score())",
    '@file:Suppress("unused")\n@[Suppress(names = ["unused", "NOTHING_TO_INLINE"]) Deprecated("legacy")]\nfun score(): Int = 9'
  ],
  [
    "useSite",
    "annotationUseSiteTarget singleAnnotation",
    "println(hour)",
    '@get:Deprecated("legacy")\nval hour = 7'
  ],
  [
    "inherit",
    "delegationSpecifiers delegationSpecifier constructorInvocation annotatedDelegationSpecifier superExpression memberModifier inheritanceModifier",
    "println(Bell().tone())",
    "open class Base { open fun tone(): Int = 3 }\nclass Bell : Base() { override fun tone(): Int = super.tone() + 2 }"
  ],
  [
    "delegate",
    "explicitDelegation",
    "println(Wrapped(Real()).value())",
    "interface Read { fun value(): Int }\nclass Real : Read { override fun value(): Int = 17 }\nclass Wrapped(val r: Read) : Read by r"
  ],
  [
    "bounds",
    "typeConstraints typeConstraint",
    "println(first(5))",
    "fun <T> first(x: T): T where T : Any = x"
  ],
  [
    "init",
    "anonymousInitializer secondaryConstructor constructorDelegationCall",
    "println(Alarm().hour)",
    "class Alarm(var hour: Int) { init { hour += 1 }\nconstructor() : this(6) }"
  ],
  [
    "companion",
    "companionObject propertyModifier",
    "println(Alarm.hour)",
    "class Alarm { companion object { const val hour = 8 } }"
  ],
  [
    "destructure",
    "multiVariableDeclaration",
    "val (h, m) = Time(6, 30)\nprintln(h * 60 + m)",
    "data class Time(val h: Int, val m: Int)"
  ],
  [
    "lazyValue",
    "propertyDelegate annotatedLambda",
    "var calls = 0\nval n by lazy { ++calls }\nprintln(calls)\nprintln(n)\nprintln(n)\nprintln(calls)"
  ],
  [
    "setter",
    "setter assignableSuffix",
    "val a = Alarm()\na.hour = 6\nprintln(a.hour)",
    "class Alarm { var hour: Int = 0\nset(value) { field = value + 1 } }"
  ],
  [
    "anonymous",
    "parametersWithOptionalType functionValueParameterWithOptionalType parameterWithOptionalType anonymousFunction",
    "val f: (Int) -> Int = fun(x): Int = x * 2\nprintln(f(3))"
  ],
  [
    "projection",
    "typeProjectionModifiers typeProjectionModifier varianceModifier",
    "println(read(Box(4)))",
    "class Box<T>(val item: T)\nfun read(b: Box<out Int>): Int = b.item"
  ],
  ["parentype", "parenthesizedType", "val h: (Int) = 4\nprintln(h)"],
  [
    "nonnull",
    "parenthesizedUserType definitelyNonNullableType",
    "println(keep<Int?>(8))",
    "fun <T> keep(x: (T) & Any): T & Any = x"
  ],
  [
    "comparison",
    "genericCallLikeComparison",
    "println(twice<Int>(7) == 7)",
    "fun <T> twice(x: T): T = x"
  ],
  [
    "parenassign",
    "parenthesizedDirectlyAssignableExpression parenthesizedAssignableExpression",
    "var n = 1; (n) = 5; (n) += 2; println(n)"
  ],
  ["literal", "objectLiteral", "val obj = object { val hour = 9 }\nprintln(obj.hour)"],
  [
    "rangeTest",
    "rangeTest",
    "val n = 4\nprintln(when(n) { !in 1..5 -> 2\nin 3..6 -> 1\nelse -> 0 })\nprintln(when(n) { !in 5..9 -> 3\nelse -> 0 })"
  ],
  [
    "catching",
    "tryExpression catchBlock finallyBlock",
    'var n = 0\ntry { throw IllegalStateException("bad") } catch (e: IllegalArgumentException) { n = 9 } catch (e: IllegalStateException) { n = 3 } finally { n += 2 }\nprintln(n)'
  ],
  [
    "reference",
    "callableReference",
    "val f = ::doubleIt\nprintln(f(4))",
    "fun doubleIt(n: Int): Int = n * 2"
  ],
  [
    "params",
    "parameterModifiers parameterModifier functionModifier",
    "println(apply { 7 })",
    "inline fun apply(crossinline f: () -> Int): Int = f() + 1"
  ],
  [
    "typed",
    "typeModifiers typeModifier",
    "val n: @Marker Int = 6\nprintln(n)",
    "@Target(AnnotationTarget.TYPE)\nannotation class Marker"
  ],
  [
    "reify",
    "typeParameterModifiers typeParameterModifier reificationModifier",
    "println(matches<Int>(8))\nprintln(matches<String>(8))\nprintln(matches<String?>(null))\nprintln(matches<Any>(null))\nprintln(matches<Any>(8))",
    "inline fun <reified T> matches(v: Any?): Boolean = v is T"
  ],
  ["platform", "platformModifier", "println(hour())", "actual fun hour(): Int = 6"]
];
