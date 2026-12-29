import fs from "node:fs";
import { accessors } from "./accessors.ts";
import { utilErrors } from "./utilErrors.ts";
import { ioErrors } from "./ioErrors.ts";
import { exceptionDetails } from "./exceptionDetails.ts";
import { diagnostics } from "./diagnostics.ts";
import { amounts } from "./amounts.ts";
import { arrays } from "./arrays.ts";
import { atomics } from "./atomics.ts";
import { awt } from "./awt.ts";
import { bigNumbers } from "./bigNumbers.ts";
import { buffers } from "./buffers.ts";
import { builders } from "./builders.ts";
import { calendar } from "./calendar.ts";
import { callbacks } from "./callbacks.ts";
import { containers } from "./containers.ts";
import { dataBuffers } from "./dataBuffers.ts";
import { descriptors } from "./descriptors.ts";
import { docScanners } from "./docScanners.ts";
import { syntaxScanners } from "./syntaxScanners.ts";
import { sourceVisitors } from "./sourceVisitors.ts";
import { eventAdapters } from "./eventAdapters.ts";
import { textEvents } from "./textEvents.ts";
import { multicast } from "./multicast.ts";
import { events } from "./events.ts";
import { functions } from "./functions.ts";
import { geometry } from "./geometry.ts";
import { images } from "./images.ts";
import { inputs } from "./inputs.ts";
import { listData } from "./listData.ts";
import { maps } from "./maps.ts";
import { outputs } from "./outputs.ts";
import { pipelines } from "./pipelines.ts";
import { printing } from "./printing.ts";
import { rasters } from "./rasters.ts";
import { rows } from "./rows.ts";
import { samples } from "./samples.ts";
import { sequences } from "./sequences.ts";
import { splitting } from "./splitting.ts";
import { sqlErrors } from "./sqlErrors.ts";
import { swing } from "./swing.ts";
import { temporal } from "./temporal.ts";
import { trees } from "./trees.ts";
import { vectors } from "./vectors.ts";
import { domCss } from "./domCss.ts";
import { domHtml } from "./domHtml.ts";
import { xmlDom } from "./xmlDom.ts";
import { accessibility } from "./accessibility.ts";
import { swingText } from "./swingText.ts";
import { factories } from "./factories.ts";
import { tableModels } from "./tableModels.ts";
import { swingActions } from "./swingActions.ts";
import { synchronizers } from "./synchronizers.ts";
import { futures } from "./futures.ts";
import { mathCalls } from "./mathCalls.ts";
import { chronology } from "./chronology.ts";
import { xmlSax } from "./xmlSax.ts";
import { componentBounds } from "./componentBounds.ts";
import { paths } from "./paths.ts";
import { wrappers } from "./wrappers.ts";
import { beanChanges } from "./beanChanges.ts";
import { xmlStax } from "./xmlStax.ts";
import { borders } from "./borders.ts";
import { imageFilters } from "./imageFilters.ts";
import { properties } from "./properties.ts";
import { undo } from "./undo.ts";
import { bitSets } from "./bitSets.ts";
import { hexFormats } from "./hexFormats.ts";
import { stringOps } from "./stringOps.ts";
import { objectOps } from "./objectOps.ts";
import { networkValues } from "./networkValues.ts";
import { charsets } from "./charsets.ts";
import { xmlTransform } from "./xmlTransform.ts";
import { xmlMore } from "./xmlMore.ts";
import { utilTime } from "./utilTime.ts";
import { timeFields } from "./timeFields.ts";
import { logging } from "./logging.ts";
import { textFormats } from "./textFormats.ts";
import { decimalFormats } from "./decimalFormats.ts";
import { awtLayouts } from "./awtLayouts.ts";
import { swingViews } from "./swingViews.ts";
import { textScanning } from "./textScanning.ts";
import { management } from "./management.ts";
import { componentViews } from "./componentViews.ts";
import { mbeanInfo } from "./mbeanInfo.ts";
import { scanners } from "./scanners.ts";
import { matchPositions } from "./matchPositions.ts";
import { priorities } from "./priorities.ts";
import { locales } from "./locales.ts";
import { swingPanes } from "./swingPanes.ts";
import { rowBindings } from "./rowBindings.ts";
import { serialRows } from "./serialRows.ts";
import { sqlStreams } from "./sqlStreams.ts";
import { zonedTime } from "./zonedTime.ts";
import { swingWidgets } from "./swingWidgets.ts";
import { addresses } from "./addresses.ts";
import { nioViews } from "./nioViews.ts";
import { naming } from "./naming.ts";
import { vectorPermutations } from "./vectorPermutations.ts";
import { filePaths } from "./filePaths.ts";
import { midi } from "./midi.ts";
import { swingResources } from "./swingResources.ts";
import { swingChoosers } from "./swingChoosers.ts";
import { dateFormats } from "./dateFormats.ts";
import { jmxValues } from "./jmxValues.ts";
import { printMedia } from "./printMedia.ts";
import { characters } from "./characters.ts";
import { imageStreams } from "./imageStreams.ts";
import { beansMore } from "./beansMore.ts";
import { stringRegex } from "./stringRegex.ts";
import { swingEditing } from "./swingEditing.ts";
import { swingStyles } from "./swingStyles.ts";
import { swingGeometry } from "./swingGeometry.ts";
import { archives } from "./archives.ts";
import { monitorValues } from "./monitorValues.ts";
import { messageFormats } from "./messageFormats.ts";
import { atomicUpdates } from "./atomicUpdates.ts";
import { imageParams } from "./imageParams.ts";
import { nameResults } from "./nameResults.ts";
import { jmxExpressions } from "./jmxExpressions.ts";
import { sqlDates } from "./sqlDates.ts";
import { sqlCells } from "./sqlCells.ts";
import { multiDelegates } from "./multiDelegates.ts";
import { synthPainters } from "./synthPainters.ts";
import { componentDelegates } from "./componentDelegates.ts";
import { swingDelegates } from "./swingDelegates.ts";
import { swingIcons } from "./swingIcons.ts";
import { timeFormats } from "./timeFormats.ts";
import { lunarDates } from "./lunarDates.ts";
import { jmxListeners } from "./jmxListeners.ts";
import { streamTokens } from "./streamTokens.ts";
import { tiffValues } from "./tiffValues.ts";
import { printValues } from "./printValues.ts";
import { contextListeners } from "./contextListeners.ts";
import { palettes } from "./palettes.ts";
import { componentColors } from "./componentColors.ts";
import { attributedText } from "./attributedText.ts";
import { streamValues } from "./streamValues.ts";
import { ldapNames } from "./ldapNames.ts";
import { swingMeasures } from "./swingMeasures.ts";
import { swingCells } from "./swingCells.ts";
import type { Case } from "./cases.ts";

// A fresh JVM and ZX program per call. Keep the API under test explicit,
// even where setup and observation necessarily use other library calls.
export const methods: Case[] = [];

function probe(
  api: string,
  expression: string,
  setup = "",
  declarations = "",
  members = ""
) {
  methods.push({
    api,
    id: `method-${api}`,
    section: "",
    expression,
    setup,
    declarations,
    members
  });
}

probe("java.lang.String.length()", "text.length()", 'String text="a🌱z";');
probe("java.lang.String.charAt(int)", "(int)text.charAt(2)", 'String text="a🌱z";');
probe(
  "java.lang.Object.getClass()",
  "obj.getClass()==Derived.class",
  "Parent obj=new Derived();",
  "class Parent {} class Derived extends Parent {}"
);
probe("java.lang.Class.getName()", "int[][].class.getName()");
probe(
  "java.lang.Class.getTypeName()",
  'int[][].class.getTypeName()+"/"+String[].class.getTypeName()+"/"+Main.class.getTypeName()'
);
probe(
  "java.lang.Class.descriptorString()",
  'initial+"/"+void.class.descriptorString()+"/"+boolean.class.descriptorString()+"/"+int[][].class.descriptorString()+"/"+String[][].class.descriptorString()+"/"+Main.class.descriptorString()+"/"+java.util.Map.Entry.class.descriptorString()',
  "",
  "",
  "static String initial = int.class.descriptorString();"
);
probe(
  "java.lang.Class.getPackageName()",
  'void.class.getPackageName()+"/"+long[][].class.getPackageName()+"/"+String.class.getPackageName()+"/"+Main[].class.getPackageName()'
);
probe(
  "java.lang.Class.isPrimitive()",
  "void.class.isPrimitive() && double.class.isPrimitive() && !int[].class.isPrimitive() && !String.class.isPrimitive()"
);
probe(
  "java.lang.Class.componentType()",
  "String[][].class.componentType()==String[].class && byte[].class.componentType()==byte.class && Main.class.componentType()==null"
);
probe(
  "java.lang.Class.getModifiers()",
  'initial+"/"+String.class.getModifiers()',
  "",
  "",
  "static int initial = java.util.Map.Entry.class.getModifiers();"
);
probe(
  "java.lang.Class.isInstance(java.lang.Object)",
  "Parent.class.isInstance(child) && !Parent.class.isInstance(null) && !Child.class.isInstance(new Parent())",
  "Child child=new Child();",
  "class Parent {} class Child extends Parent {}"
);
probe("java.lang.Class.isArray()", "!int.class.isArray() && String[].class.isArray()");
probe(
  "java.lang.Class.getComponentType()",
  "int[].class.getComponentType()==int.class && int.class.getComponentType()==null"
);
probe(
  "java.lang.Class.forName(java.lang.String)",
  "matched",
  'boolean matched=false; try {matched=Class.forName("$PACKAGE.Main")==Main.class;} catch(ClassNotFoundException ex) {throw new RuntimeException();}'
);
probe(
  "java.lang.Class.getClassLoader()",
  "Main.class.getClassLoader()!=null && String.class.getClassLoader()==null"
);
probe(
  "java.lang.ClassLoader.loadClass(java.lang.String)",
  "matched",
  'boolean matched=false; var loader=Main.class.getClassLoader(); try {matched=loader.loadClass("$PACKAGE.Main")==Main.class;} catch(ClassNotFoundException ex){throw new RuntimeException();}'
);
const marker =
  "import java.lang.annotation.*; @Retention(RetentionPolicy.RUNTIME) @interface Marker { int value(); } @Marker(51) class Item {}";
probe(
  "java.lang.Class.isAnnotationPresent(java.lang.Class)",
  "Item.class.isAnnotationPresent(Marker.class) && !Main.class.isAnnotationPresent(Marker.class)",
  "",
  marker
);
probe(
  "java.lang.Class.getAnnotation(java.lang.Class)",
  "Item.class.getAnnotation(Marker.class).value()",
  "",
  marker
);
probe(
  "java.lang.Class.getAnnotationsByType(java.lang.Class)",
  "Item.class.getAnnotationsByType(Marker.class).length + Main.class.getAnnotationsByType(Marker.class).length",
  "",
  marker
);
probe(
  "java.lang.Class.getModule()",
  "Item.class.getModule()==Main.class.getModule()",
  "",
  "class Item {}"
);
probe("java.lang.Module.isNamed()", "Main.class.getModule().isNamed()");
probe("java.lang.Module.getName()", "Main.class.getModule().getName()==null");
probe("java.lang.Module.getLayer()", "Main.class.getModule().getLayer()==null");
probe(
  "java.lang.Module.isOpen(java.lang.String)",
  'Main.class.getModule().isOpen("$PACKAGE")'
);
probe(
  "java.lang.Module.isExported(java.lang.String)",
  'Main.class.getModule().isExported("$PACKAGE")'
);

function field(api: string, body: string) {
  probe(
    api,
    "observed",
    `Box box=new Box(7); int observed=0; try { var field=Box.class.getDeclaredField("n"); ${body} } catch(ReflectiveOperationException ex){throw new RuntimeException();}`,
    "class Box { final int n; Box(int x){n=x;} }"
  );
}

field(
  "java.lang.Class.getDeclaredField(java.lang.String)",
  'observed=field.getInt(box); try { Box.class.getDeclaredField("missing"); observed=-1; } catch(NoSuchFieldException ex){observed++;}'
);
field(
  "java.lang.reflect.Field.getInt(java.lang.Object)",
  "observed=field.getInt(new Box(-12));"
);
field(
  "java.lang.reflect.Field.setInt(java.lang.Object,int)",
  "field.setAccessible(true); field.setInt(box,41); observed=box.n;"
);
field(
  "java.lang.reflect.Field.setAccessible(boolean)",
  "field.setAccessible(true); field.setInt(box,9); field.setAccessible(false); try {field.setInt(box,12);} catch(IllegalAccessException ex){observed=box.n;}"
);
probe(
  "java.lang.Thread.currentThread()",
  "t==Thread.currentThread()",
  "Thread t=Thread.currentThread();"
);
probe(
  "java.lang.Thread.holdsLock(java.lang.Object)",
  "inside && !Thread.holdsLock(lock)",
  "Main lock=new Main(); boolean inside=false; synchronized(lock){inside=Thread.holdsLock(lock);}"
);
probe(
  "java.lang.Thread.interrupt()",
  "Thread.currentThread().isInterrupted()",
  "Thread.currentThread().interrupt();"
);
probe(
  "java.lang.Thread.interrupted()",
  "Thread.interrupted() && !Thread.interrupted()",
  "Thread.currentThread().interrupt();"
);
probe(
  "java.lang.Thread.isInterrupted()",
  "t.isInterrupted() && t.isInterrupted()",
  "Thread t=Thread.currentThread(); t.interrupt();"
);
probe(
  "java.lang.Thread.sleep(long)",
  "caught && !Thread.interrupted()",
  "Thread.currentThread().interrupt(); boolean caught=false; try {Thread.sleep(0);} catch(InterruptedException ex){caught=true;}"
);
const worker = "Thread t=new Thread(() -> { count++; });";
const run =
  "t.start(); try { t.join(); } catch(InterruptedException ex){ throw new RuntimeException(); }";
probe("java.lang.Thread.start()", "count", worker + run, "", "static int count=2;");
probe(
  "java.lang.Thread.join()",
  "count==1 && !t.isAlive()",
  worker + run,
  "",
  "static int count;"
);
probe(
  "java.lang.Thread.isAlive()",
  "Thread.currentThread().isAlive() && !before && !t.isAlive()",
  worker + "boolean before=t.isAlive();" + run,
  "",
  "static int count;"
);
const output = "var bytes=new ByteArrayOutputStream();";

function stream(api: string, expression: string, body: string) {
  probe(api, expression, output + body, "import java.io.*;");
}

stream("java.io.ByteArrayOutputStream.ByteArrayOutputStream()", "bytes.size()", "");
stream(
  "java.io.ByteArrayOutputStream.size()",
  "bytes.size()",
  "bytes.write(1);bytes.write(2);bytes.write(3);"
);
stream(
  "java.io.ByteArrayOutputStream.write(int)",
  "bytes.toByteArray()[0]",
  "bytes.write(321);"
);
stream(
  "java.io.ByteArrayOutputStream.toByteArray()",
  "bytes.toByteArray()[0]",
  "bytes.write(33); var snapshot=bytes.toByteArray(); snapshot[0]=8;"
);
stream(
  "java.io.PrintStream.PrintStream(java.io.OutputStream)",
  "bytes.size()",
  'var sink=new PrintStream(bytes); sink.println("test");'
);
stream(
  "java.io.PrintStream.println(int)",
  "bytes.size()*100+bytes.toByteArray()[0]",
  "var sink=new PrintStream(bytes); sink.println(-45);"
);
stream(
  "java.io.PrintStream.println(boolean)",
  "bytes.size()*100+bytes.toByteArray()[0]",
  "var sink=new PrintStream(bytes); sink.println(false);"
);
stream(
  "java.io.PrintStream.println(java.lang.String)",
  "bytes.size()*100+bytes.toByteArray()[4]",
  'var sink=new PrintStream(bytes); sink.println("🌱Z");'
);
stream(
  "java.lang.System.setOut(java.io.PrintStream)",
  "bytes.toByteArray()[0]",
  "var original=System.out; System.setOut(new PrintStream(bytes)); System.out.println(91); System.setOut(original);"
);

for (const type of ["String", "CharSequence"]) {
  const setup = `${type} text="a🌱z";`;
  probe(
    `java.lang.${type}.subSequence(int,int)`,
    "text.subSequence(1,3).toString()",
    setup
  );
  probe(`java.lang.${type}.toString()`, "text.toString()", setup);
}
probe("java.lang.CharSequence.length()", "s.length()", 'CharSequence s="🌱abc";');
probe(
  "java.lang.CharSequence.charAt(int)",
  "(int)s.charAt(1)",
  'CharSequence s="🌱abc";'
);

for (const method of ["notify", "notifyAll"]) {
  probe(
    `java.lang.Object.${method}()`,
    "observed",
    `Main lock=new Main(); int observed=0; synchronized(lock){lock.${method}(); observed++;} try {lock.${method}();} catch(IllegalMonitorStateException ex){observed+=2;}`
  );
}
probe(
  "java.lang.Object.wait()",
  "caught && !Thread.interrupted()",
  "Main lock=new Main(); boolean caught=false; synchronized(lock){Thread.currentThread().interrupt(); try {lock.wait();} catch(InterruptedException ex){caught=Thread.holdsLock(lock);}}"
);
probe(
  "java.lang.Thread.Thread(java.lang.Runnable)",
  "count",
  worker + run,
  "",
  "static int count=41;"
);
const weak = "import java.lang.ref.WeakReference; class Item {}";
probe(
  "java.lang.ref.WeakReference.WeakReference(java.lang.Object)",
  "ref.get()==Item.class",
  "var ref=new WeakReference<>(Item.class);",
  weak
);
probe(
  "java.lang.ref.Reference.get()",
  "a.get()==Item.class && b.get()==Main.class",
  "var a=new WeakReference<>(Item.class); var b=new WeakReference<>(Main.class);",
  weak
);
const stages = "enum Stage { OPEN, IN_PROGRESS, CLOSED }";
probe("java.lang.Enum.name()", "Stage.IN_PROGRESS.name()", "", stages);
probe(
  "java.lang.Enum.ordinal()",
  "Stage.CLOSED.ordinal()*10+Stage.OPEN.ordinal()",
  "",
  stages
);
probe(
  "java.lang.Thread.setDaemon(boolean)",
  "caught && t.isAlive() && !t.isDaemon()",
  "Thread t=Thread.currentThread(); boolean caught=false; try {t.setDaemon(true);} catch(IllegalThreadStateException ex){caught=true;}"
);
probe(
  "java.lang.Thread.isDaemon()",
  "inherited && !Thread.currentThread().isDaemon()",
  "Thread t=new Thread(() -> {Thread child=new Thread(() -> {}); inherited=child.isDaemon();}); t.setDaemon(true);" +
    run,
  "",
  "static boolean inherited=false;"
);

// The second occurrence starts at UTF-16 offset 4, after a surrogate pair.
for (const [signature, call] of [
  ["startsWith(java.lang.String)", 'startsWith("ab🌱")'],
  ["startsWith(java.lang.String,int)", 'startsWith("ab",4)'],
  ["endsWith(java.lang.String)", 'endsWith("🌱ab")'],
  ["indexOf(java.lang.String)", 'indexOf("🌱")'],
  ["indexOf(java.lang.String,int)", 'indexOf("ab",1)'],
  ["lastIndexOf(java.lang.String)", 'lastIndexOf("ab")'],
  ["lastIndexOf(java.lang.String,int)", 'lastIndexOf("ab",3)'],
  ["substring(int)", "substring(4)"],
  ["substring(int,int)", "substring(2,4)"],
  ["repeat(int)", "repeat(2)"],
  ["concat(java.lang.String)", 'concat("🌱")']
]) {
  probe(`java.lang.String.${signature}`, `s.${call}`, 'String s="ab🌱ab";');
}

// Each line uses the actual public field or method. The JVM supplies the
// expected names, declaration order, array size and singleton identity.
for (const line of fs
  .readFileSync(new URL("./enums.tsv", import.meta.url), "utf8")
  .trimEnd()
  .split("\n")) {
  const [owner, ...names] = line.split("\t");
  const last = names.at(-1)!;
  function check(member: string, expression: string) {
    const api = `${owner}.${member}`;
    methods.push({ id: `enum-${api}`, section: "", api, batch: true, expression });
  }
  for (const name of names) {
    // Preview-only in Java 21. Retain its ordinal in the compiler table.
    if (owner === "com.sun.source.tree.Tree.Kind" && name === "ANY_PATTERN") {
      continue;
    }
    const field = `${owner}.${name}`;
    check(name, `${field}.name()+"/"+${field}.ordinal()`);
  }
  check(
    "values()",
    `${owner}.values().length+"/"+${owner}.values()[${names.length - 1}].name()`
  );
  check("valueOf(java.lang.String)", `${owner}.valueOf("${last}")==${owner}.${last}`);
}

for (const api of fs
  .readFileSync(new URL("./types.tsv", import.meta.url), "utf8")
  .trimEnd()
  .split("\n")) {
  methods.push({
    id: `type-${api}`,
    section: "",
    api,
    batch: true,
    expression: `${api}.class.getName()+"/"+${api}.class.getModifiers()`
  });
}

// Every constructor has its own observable result. The cause-only overload
// derives its message from the cause, while an explicit message overrides it.
const cause = 'new java.lang.Throwable("root")';
for (const line of fs
  .readFileSync(new URL("./throwables.tsv", import.meta.url), "utf8")
  .trimEnd()
  .split("\n")) {
  const [owner, mask] = line.split("\t");
  const ctor = `${owner}.${owner.split(".").at(-1)}`;
  const signatures = [
    ["", "", "toString()"],
    ["java.lang.String", '"detail 🌱"', "toString()"],
    ["java.lang.Throwable", cause, "getMessage()"],
    [
      "java.lang.String,java.lang.Throwable",
      `"detail",${cause}`,
      "getCause().getMessage()"
    ]
  ];
  for (const [index, [parameters, args, observe]] of signatures.entries()) {
    if (!(Number(mask) & (1 << index))) {
      continue;
    }
    const api = `${ctor}(${parameters})`;
    methods.push({
      id: `throwable-${api}`,
      section: "",
      api,
      batch: true,
      expression: `new ${owner}(${args}).${observe}`
    });
  }
}
for (const [member, expression] of [
  ["getMessage()", `new java.lang.Throwable("detail",${cause}).getMessage()`],
  ["getLocalizedMessage()", `new java.lang.Throwable("hola 🌱").getLocalizedMessage()`],
  ["getCause()", `new java.lang.Throwable("wrapper",${cause}).getCause().toString()`],
  ["toString()", 'new java.lang.Throwable("").toString()']
]) {
  const api = `java.lang.Throwable.${member}`;
  methods.push({ id: `throwable-${api}`, section: "", api, batch: true, expression });
}

methods.push(
  ...descriptors,
  ...arrays,
  ...buffers,
  ...sequences,
  ...maps,
  ...vectors,
  ...geometry,
  ...calendar,
  ...swing,
  ...bigNumbers,
  ...awt,
  ...xmlDom,
  ...domCss,
  ...domHtml,
  ...listData,
  ...containers,
  ...atomics,
  ...printing,
  ...events,
  ...multicast,
  ...textEvents,
  ...eventAdapters,
  ...sourceVisitors,
  ...syntaxScanners,
  ...docScanners,
  ...accessors,
  ...utilErrors,
  ...ioErrors,
  ...exceptionDetails,
  ...diagnostics,
  ...builders,
  ...temporal,
  ...amounts,
  ...dataBuffers,
  ...samples,
  ...rasters,
  ...images,
  ...inputs,
  ...outputs,
  ...trees,
  ...rows,
  ...sqlErrors,
  ...pipelines,
  ...functions,
  ...callbacks,
  ...accessibility,
  ...swingText,
  ...factories,
  ...tableModels,
  ...swingActions,
  ...synchronizers,
  ...futures,
  ...mathCalls,
  ...chronology,
  ...xmlSax,
  ...componentBounds,
  ...paths,
  ...wrappers,
  ...beanChanges,
  ...xmlStax,
  ...borders,
  ...imageFilters,
  ...properties,
  ...undo,
  ...bitSets,
  ...hexFormats,
  ...stringOps,
  ...objectOps,
  ...networkValues,
  ...charsets,
  ...xmlTransform,
  ...xmlMore,
  ...utilTime,
  ...timeFields,
  ...logging,
  ...textFormats,
  ...decimalFormats,
  ...awtLayouts,
  ...swingViews,
  ...textScanning,
  ...management,
  ...componentViews,
  ...mbeanInfo,
  ...scanners,
  ...matchPositions,
  ...priorities,
  ...locales,
  ...swingPanes,
  ...rowBindings,
  ...serialRows,
  ...sqlStreams,
  ...zonedTime,
  ...swingWidgets,
  ...addresses,
  ...nioViews,
  ...naming,
  ...vectorPermutations,
  ...filePaths,
  ...midi,
  ...swingResources,
  ...swingChoosers,
  ...dateFormats,
  ...jmxValues,
  ...printMedia,
  ...characters,
  ...imageStreams,
  ...beansMore,
  ...stringRegex,
  ...swingEditing,
  ...swingStyles,
  ...swingGeometry,
  ...archives,
  ...monitorValues,
  ...messageFormats,
  ...atomicUpdates,
  ...imageParams,
  ...nameResults,
  ...jmxExpressions,
  ...sqlDates,
  ...sqlCells,
  ...swingDelegates,
  ...multiDelegates,
  ...componentDelegates,
  ...synthPainters,
  ...swingIcons,
  ...timeFormats,
  ...lunarDates,
  ...jmxListeners,
  ...streamTokens,
  ...tiffValues,
  ...printValues,
  ...contextListeners,
  ...palettes,
  ...componentColors,
  ...attributedText,
  ...streamValues,
  ...ldapNames,
  ...swingMeasures,
  ...swingCells,
  ...splitting
);
