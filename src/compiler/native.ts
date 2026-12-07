import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { schema, OP, encode, validate } from "../zx/format.ts";
export const root = path.resolve(
  path.dirname(fileURLToPath(import.meta.url)),
  "../..",
);
/* Inspect ordinary JSX calls, including those in imported ZX modules. */
export function usesElement(program,tag:string): boolean {
  return program.view>=0 && program.functions.some(fn=>{
    const definitions=new Map<number,number[]>();
    return fn.code.some(op=>{
      if(op[0]===OP.CALL && op.length===6) {
        const callee=definitions.get(op[2]),name=definitions.get(op[3]);
        if(callee?.[0]===OP.BUILTIN && callee[2]===4 && name?.[0]===OP.STRING && program.strings[name[2]]===tag) return true;
      }
      definitions.set(op[1],op);return false;
    });
  });
}
export const bodies = {
  UNDEFINED: "R(a[0])=zx_void();",
  NUMBER:
    "{ uint64_t bits=(uint64_t)a[1]|((uint64_t)a[2]<<32); double value; memcpy(&value,&bits,8); R(a[0])=zx_number(value); }",
  BOOLEAN: "R(a[0])=zx_boolean(a[1]);",
  STRING: "R(a[0])=S(a[1]);",
  RESOURCE: "R(a[0])=zx_resource(r,a[1]);",
  SERVICE: "R(a[0])=zx_service(r,S(a[1]));",
  NULL: "R(a[0])=zx_null();",
  MOVE: "R(a[0])=R(a[1]);",
  LOCAL_GET: "R(a[0])=*zx_local(&frame,a[1]);",
  LOCAL_NEW:
    'if(a[0]>=frame.nlocals)zx_error("bad local");frame.locals[a[0]]=zx_cell(r,R(a[1]));',
  LOCAL_SET: "*zx_local(&frame,a[0])=R(a[1]);",
  GLOBAL_GET: "R(a[0])=*zx_global(r,a[1],a[2]);",
  GLOBAL_SET: "*zx_global(r,a[0],a[1])=R(a[2]);",
  CAPTURE_GET: "R(a[0])=*zx_capture(&frame,a[1]);",
  CAPTURE_SET: "*zx_capture(&frame,a[0])=R(a[1]);",
  BINARY: "R(a[0])=zx_binary(r,a[1],R(a[2]),R(a[3]));",
  UNARY: "R(a[0])=zx_unary(r,a[1],R(a[2]));",
  CALL: "{ size_t n=count-2; ZxValue values[n?n:1]; for(size_t i=0;i<n;i++)values[i]=R(a[i+2]); R(a[0])=zx_call(r,R(a[1]),values,n); }",
  RETURN: "return zx_return(r,&frame,R(a[0]));",
  CLOSURE:
    "{ size_t n=count-2; ZxValue values[n?n:1]; for(size_t i=0;i<n;i++)values[i]=R(a[i+2]); R(a[0])=zx_closure(r,a[1],values,n); }",
  ARRAY:
    "{ size_t n=count-1; ZxValue values[n?n:1]; for(size_t i=0;i<n;i++)values[i]=R(a[i+1]); R(a[0])=zx_array(r,values,n); }",
  OBJECT:
    "{ size_t n=(count-1)/2; ZxValue keys[n?n:1],values[n?n:1]; for(size_t i=0;i<n;i++){keys[i]=S(a[i*2+1]);values[i]=R(a[i*2+2]);} R(a[0])=zx_object(r,keys,values,n); }",
  GET: "R(a[0])=zx_get(r,R(a[1]),R(a[2]));",
  SET: "zx_set(r,R(a[0]),R(a[1]),R(a[2]));",
  BUILTIN: "R(a[0])=zx_builtin(r,a[1]);",
  METHOD:
    "{ size_t n=count-3; ZxValue values[n?n:1]; for(size_t i=0;i<n;i++)values[i]=R(a[i+3]); R(a[0])=zx_method(r,R(a[1]),S(a[2]),values,n); }",
  CELL_LOCAL:
    'if(a[1]>=frame.nlocals)zx_error("bad local capture");R(a[0])=frame.locals[a[1]];',
  CELL_CAPTURE:
    'if(a[1]>=closure.heap->length)zx_error("bad capture");R(a[0])=closure.heap->items[a[1]];',
};
export function generate() {
  fs.mkdirSync(path.join(root, "build/zx"), { recursive: true });
  const header =
    `/* Generated from src/zx/format.ts. */\n#ifndef ZIRAN_ZX_OPCODES_H\n#define ZIRAN_ZX_OPCODES_H\n` +
    schema.map(([n, id]) => `#define ZX_OP_${n} ${id}`).join("\n") +
    "\nstatic const int zx_operand_counts[]={0," +
    schema.map(([, , n]) => n).join(",") +
    "};\n#endif\n";
  const dispatch =
    "/* Generated from the shared C instruction semantics. */\n" +
    schema
      .map(
        ([n, id]) =>
          `case ${id}: ${n === "JUMP" ? "pc=a[0]-1;continue;" : n === "BRANCH" ? "if(!zx_truth(R(a[0]))){pc=a[1]-1;continue;}" : bodies[n]} break;`,
      )
      .join("\n") +
    "\n";
  for (const [name, body] of [
    ["opcodes.h", header],
    ["dispatch.inc", dispatch],
  ]) {
    const file = path.join(root, "build/zx", name);
    if (!fs.existsSync(file) || fs.readFileSync(file, "utf8") !== body)
      fs.writeFileSync(file, body);
  }
}
export function emitC(program) {
  validate(program);
  const names = new Map(schema.map(([n, id]) => [id, n]));
  const metadata = {
    ...program,
    functions: program.functions.map((f) => ({
      ...f,
      code: [[OP.RETURN, 0]],
      registers: Math.max(1, f.registers),
    })),
  };
  const bytes = encode(metadata);
  const images = program.view >= 0 && program.resources?.some(resource => resource.mime.startsWith("image/"));
  let text = '#include "zx/runtime.h"\n#include <string.h>\n';
  for (let i = 0; i < program.functions.length; i++) {
    const f = program.functions[i];
    // The function's register count is fixed in its embedded metadata. Keep
    // the bounds check, but expose it to C so constant operands fold away.
    text += `static ZxValue fn_${i}(ZxRuntime *r,ZxValue closure,const ZxValue *args,size_t argc){\nZxFrame frame=zx_frame(r,closure,args,argc);r->frame=&frame;\n#define R(i) (*((i)<${Math.max(1, f.registers)}?&frame.registers[(i)]:(zx_error("bad register"),&frame.registers[0])))\n#define S(i) ((i)<r->program.string_count?r->program.strings[(i)]:(zx_error("bad string reference"),zx_void()))\n`;
    const labels = new Set(
      f.code
        .filter(
          (x) => names.get(x[0]) === "JUMP" || names.get(x[0]) === "BRANCH",
        )
        .map((x) => x.at(-1)),
    );
    f.code.forEach((op, index) => {
      const name = names.get(op[0]),
        a = op.slice(1);
      if (labels.has(index)) text += `L${index}:;\n`;
      text += "zx_safepoint(r);\n";
      if (name === "JUMP") text += `goto L${a[0]};\n`;
      else if (name === "BRANCH")
        text += `if(!zx_truth(R(${a[0]})))goto L${a[1]};\n`;
      else
        text += `{ const uint32_t a[]={${a.join(",")}};const size_t count=${a.length};(void)a;(void)count;${bodies[name]} }\n`;
    });
    text += 'zx_error("function has no return");\n#undef R\n#undef S\n}\n';
  }
  text += "static const unsigned char image[]={\n";
  for (let i = 0; i < bytes.length; i += 24)
    text += Array.from(bytes.subarray(i, i + 24)).join(",") + ",\n";
  text += "};\n";
  if (program.view >= 0) text += "int zx_ui_run(ZxRuntime *);\nvoid zx_data_prepare(ZxRuntime *);\n";
  if (images) text += "void x11_images_prepare(void);\n";
  if (usesElement(program,"svg")) text += "void x11_svg_prepare(void);\n";
  text += "void zx_host_prepare(ZxRuntime *);\nint main(void){ZxRuntime r={0};zx_load(&r,image,sizeof image);zx_host_prepare(&r);\n#ifdef ZIRAN_PREPARE_SERVICES\nZIRAN_PREPARE_SERVICES(&r,NULL);\n#endif\n";
  program.functions.forEach(
    (_, i) => (text += `r.program.functions[${i}].native=fn_${i};\n`),
  );
  if (program.view >= 0) text += "zx_data_prepare(&r);";
  if (images) text += "x11_images_prepare();";
  if (usesElement(program,"svg")) text += "x11_svg_prepare();";
  text += "zx_start(&r);";
  if (program.view >= 0) text += "zx_ui_run(&r);";
  text += "zx_dispose(&r);return 0;}\n";
  return text;
}
