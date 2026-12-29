import type { Probes } from "../typescript/probes.ts";
import { browserProbes } from "./browser.ts";

const base = "WebGLRenderingContextBase";
const second = "WebGL2RenderingContextBase";
const overload = "WebGLRenderingContextOverloads";
const overload2 = "WebGL2RenderingContextOverloads";

function context(version: 1 | 2) {
  return `const canvas=document.createElement("canvas");canvas.width=4;canvas.height=4;
    const gl=canvas.getContext("${version === 1 ? "webgl" : "webgl2"}",{antialias:false,preserveDrawingBuffer:true})!;`;
}

const one = context(1),
  two = context(2);
const buffer = `const buf=gl.createBuffer()!;gl.bindBuffer(gl.ARRAY_BUFFER,buf);`;
const texture = `const tex=gl.createTexture()!;gl.bindTexture(gl.TEXTURE_2D,tex);`;
const framebuffer = `const fb=gl.createFramebuffer()!;gl.bindFramebuffer(gl.FRAMEBUFFER,fb);`;
const renderbuffer = `const rb=gl.createRenderbuffer()!;gl.bindRenderbuffer(gl.RENDERBUFFER,rb);gl.renderbufferStorage(gl.RENDERBUFFER,gl.RGBA4,3,2);`;
const pixel = `const out=new Uint8Array(4);gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,out);print(out.join(),gl.getError());`;
const red = `gl.clearColor(1,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT);`;
const image = `gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,2,2,0,gl.RGBA,gl.UNSIGNED_BYTE,null);`;
const attach = `gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,tex,0);`;
const storage = `gl.bufferData(gl.ARRAY_BUFFER,new Uint8Array([3,5,7,9]),gl.STATIC_DRAW);`;
const read = `const values=new Uint8Array(4);gl.getBufferSubData(gl.ARRAY_BUFFER,0,values);print(values.join(),gl.getError());`;

export function webglObjects(p: Probes) {
  const { run, group } = browserProbes(p);
  // A default-looking result alone cannot show whether the option was read.
  for (const [name, value] of [
    ["desynchronized", "true"],
    ["failIfMajorPerformanceCaveat", "false"],
    ["powerPreference", '"low-power" as const'],
    ["xrCompatible", "false"]
  ]) {
    run(
      "WebGLContextAttributes." + name,
      `const canvas=document.createElement("canvas");let reads=0;
       const gl=canvas.getContext("webgl",{get ${name}(){reads++;return ${value};}})!;
       const actual=gl.getContextAttributes()!;
       print(reads,actual.${name},gl===canvas.getContext("webgl"));`
    );
  }
  for (const [name, setup, create] of [
    ["Buffer", one, "createBuffer()"],
    ["Framebuffer", one, "createFramebuffer()"],
    ["Renderbuffer", one, "createRenderbuffer()"],
    ["Texture", one, "createTexture()"],
    ["Shader", one, "createShader(gl.VERTEX_SHADER)"],
    ["Program", one, "createProgram()"],
    ["Sampler", two, "createSampler()"],
    ["Query", two, "createQuery()"],
    ["VertexArrayObject", two, "createVertexArray()"],
    ["TransformFeedback", two, "createTransformFeedback()"],
    ["Sync", two, "fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE,0)"]
  ]) {
    const type = `WebGL${name}`;
    const make = setup + `const a=gl.${create}!;`;
    run(
      type,
      make + `print(a instanceof ${type},a!==gl.${create},gl instanceof ${type});`
    );
    run(
      type + ".prototype",
      make +
        `print(Object.getPrototypeOf(a)===${type}.prototype,${type}.prototype.constructor===${type});`
    );
  }
  for (const [name, target] of [
    ["Buffer", "ARRAY_BUFFER"],
    ["Framebuffer", "FRAMEBUFFER"],
    ["Texture", "TEXTURE_2D"],
    ["Renderbuffer", "RENDERBUFFER"],
    ["VertexArray", "VERTEX_ARRAY"],
    ["TransformFeedback", "TRANSFORM_FEEDBACK"]
  ]) {
    const is2 = name === "VertexArray" || name === "TransformFeedback";
    const owner = is2 ? second : base;
    const make = (is2 ? two : one) + `const a=gl.create${name}()!;`;
    const bind = (value: string) =>
      `gl.bind${name}(${name === "VertexArray" ? "" : `gl.${target},`}${value});`;
    const binding =
      target === "TEXTURE_2D" ? "TEXTURE_BINDING_2D" : target + "_BINDING";
    const check = `print(gl.getParameter(gl.${binding})===a,gl.is${name}(a),gl.getError());`;
    group(owner, make, {
      [`create${name}`]:
        `print(a!==null,a!==gl.create${name}(),gl.getError());` + bind("a") + check,
      [`bind${name}`]: bind("a") + check + bind("null") + check,
      [`delete${name}`]: bind("a") + check + `gl.delete${name}(a);` + check,
      [`is${name}`]:
        `print(gl.is${name}(null),gl.is${name}(a));` +
        bind("a") +
        `print(gl.is${name}(a));gl.delete${name}(a);print(gl.is${name}(a));`
    });
  }
  group(base, one, {
    pixelStorei: `gl.pixelStorei(gl.UNPACK_ALIGNMENT,1);gl.pixelStorei(gl.PACK_ALIGNMENT,2);print(gl.getParameter(gl.UNPACK_ALIGNMENT),gl.getParameter(gl.PACK_ALIGNMENT));gl.pixelStorei(gl.PACK_ALIGNMENT,3);print(gl.getError(),gl.getParameter(gl.PACK_ALIGNMENT));`,
    unpackColorSpace: `print(gl.unpackColorSpace);gl.unpackColorSpace="display-p3";print(gl.unpackColorSpace);`,
    getSupportedExtensions: `const list=gl.getSupportedExtensions()!;print(list.length>0,new Set(list).size===list.length,list.includes("WEBGL_lose_context"),list.includes("not_an_extension"));`,
    getExtension: `const e=gl.getExtension("WEBGL_lose_context");print(e!==null,e===gl.getExtension("webgl_lose_context"),gl.getExtension("not_an_extension"));`,
    getBufferParameter:
      buffer +
      storage +
      `print(gl.getBufferParameter(gl.ARRAY_BUFFER,gl.BUFFER_SIZE),gl.getBufferParameter(gl.ARRAY_BUFFER,gl.BUFFER_USAGE)===gl.STATIC_DRAW);`,
    checkFramebufferStatus:
      framebuffer +
      `print(gl.checkFramebufferStatus(gl.FRAMEBUFFER));` +
      texture +
      image +
      attach +
      `print(gl.checkFramebufferStatus(gl.FRAMEBUFFER));`,
    framebufferTexture2D: texture + image + framebuffer + attach + red + pixel,
    framebufferRenderbuffer:
      renderbuffer +
      framebuffer +
      `gl.framebufferRenderbuffer(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.RENDERBUFFER,rb);` +
      red +
      pixel,
    getFramebufferAttachmentParameter:
      texture +
      image +
      framebuffer +
      attach +
      `print(gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.FRAMEBUFFER_ATTACHMENT_OBJECT_NAME)===tex,gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE)===gl.TEXTURE);`,
    getRenderbufferParameter:
      renderbuffer +
      `print(gl.getRenderbufferParameter(gl.RENDERBUFFER,gl.RENDERBUFFER_WIDTH),gl.getRenderbufferParameter(gl.RENDERBUFFER,gl.RENDERBUFFER_HEIGHT));`,
    renderbufferStorage:
      renderbuffer +
      `print(gl.getRenderbufferParameter(gl.RENDERBUFFER,gl.RENDERBUFFER_WIDTH));gl.renderbufferStorage(gl.RENDERBUFFER,gl.RGBA4,5,4);print(gl.getRenderbufferParameter(gl.RENDERBUFFER,gl.RENDERBUFFER_WIDTH),gl.getError());`,
    copyTexImage2D:
      red +
      texture +
      `gl.copyTexImage2D(gl.TEXTURE_2D,0,gl.RGBA,0,0,2,2,0);` +
      framebuffer +
      attach +
      pixel,
    copyTexSubImage2D:
      red +
      texture +
      image +
      `gl.copyTexSubImage2D(gl.TEXTURE_2D,0,0,0,0,0,1,1);` +
      framebuffer +
      attach +
      pixel,
    generateMipmap:
      texture +
      `gl.generateMipmap(gl.TEXTURE_2D);print(gl.getError());` +
      image +
      `gl.generateMipmap(gl.TEXTURE_2D);print(gl.getError());`,
    getTexParameter:
      texture +
      `print(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S));gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);print(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S));`,
    texParameteri:
      texture +
      `gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);print(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER),gl.getError());`,
    texParameterf:
      texture +
      `gl.texParameterf(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);print(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER),gl.getError());`
  });
  for (const version of [1, 2] as const) {
    const owner = version === 1 ? overload : overload2;
    const offset = version === 1 ? "" : ",1";
    const bytes = version === 1 ? "[11,22,33,255]" : "[0,11,22,33,255]";
    group(owner, context(version), {
      bufferData:
        buffer +
        `gl.bufferData(gl.ARRAY_BUFFER,new Uint8Array([1,2,3,4]),gl.DYNAMIC_DRAW${offset});print(gl.getBufferParameter(gl.ARRAY_BUFFER,gl.BUFFER_SIZE),gl.getBufferParameter(gl.ARRAY_BUFFER,gl.BUFFER_USAGE),gl.getError());`,
      bufferSubData:
        buffer +
        storage +
        `gl.bufferSubData(gl.ARRAY_BUFFER,1,new Uint8Array([8,9])${offset});print(gl.getError());` +
        (version === 2 ? read : "") +
        `gl.bufferSubData(gl.ARRAY_BUFFER,4,new Uint8Array([1]));print(gl.getError());`,
      texImage2D:
        texture +
        `gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,1,1,0,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array(${bytes})${offset});` +
        framebuffer +
        attach +
        pixel,
      texSubImage2D:
        texture +
        image +
        `gl.texSubImage2D(gl.TEXTURE_2D,0,0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array(${bytes})${offset});` +
        framebuffer +
        attach +
        pixel,
      compressedTexImage2D:
        texture +
        `gl.compressedTexImage2D(gl.TEXTURE_2D,0,gl.RGBA,4,4,0,new Uint8Array(8)${offset});print(gl.getError(),gl.getError());`,
      compressedTexSubImage2D:
        texture +
        image +
        `gl.compressedTexSubImage2D(gl.TEXTURE_2D,0,0,0,2,2,gl.RGBA,new Uint8Array(8)${offset});print(gl.getError(),gl.getError());`
    });
  }
  shaders(p);
  webgl2(p);
}

// The vertex shader consumes the whole uniform to keep it active at link time.
function program(type = "vec4", expression = "value", modern = false) {
  const vert =
    (modern ? "#version 300 es\nin" : "attribute") +
    ` vec4 position; uniform ${type} value;
    void main(){gl_Position=position+vec4(float(${expression}))*0.01;gl_PointSize=2.0;}`;
  const frag = modern
    ? "#version 300 es\nprecision mediump float;out vec4 color;void main(){color=vec4(1,0,0,1);}"
    : "precision mediump float;void main(){gl_FragColor=vec4(1,0,0,1);}";
  return `const vs=gl.createShader(gl.VERTEX_SHADER)!,fs=gl.createShader(gl.FRAGMENT_SHADER)!,prog=gl.createProgram()!;
    gl.shaderSource(vs,${JSON.stringify(vert)});gl.shaderSource(fs,${JSON.stringify(frag)});
    gl.compileShader(vs);gl.compileShader(fs);gl.attachShader(prog,vs);gl.attachShader(prog,fs);gl.bindAttribLocation(prog,2,"position");`;
}

const link = `gl.linkProgram(prog);if(!gl.getProgramParameter(prog,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(prog)!);gl.useProgram(prog);`;
const location = `const loc=gl.getUniformLocation(prog,"value")!;`;
const fetchValue = `print(gl.getUniform(prog,loc).toString(),gl.getError());`;
const draw = `gl.vertexAttrib4f(2,-0.75,-0.75,0,1);`;
const indices = `const idx=gl.createBuffer();gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,idx);gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,new Uint8Array([0]),gl.STATIC_DRAW);`;

function shaders(p: Probes) {
  const { run, group } = browserProbes(p);
  const shader = `const vs=gl.createShader(gl.VERTEX_SHADER)!;`;
  const source = `gl.shaderSource(vs,"void main(){gl_Position=vec4(0.0);}");`;
  const bad = `gl.shaderSource(vs,"broken");gl.compileShader(vs);`;
  group(base, one, {
    createShader: shader + `print(gl.isShader(vs),gl.createShader(0),gl.getError());`,
    deleteShader:
      shader +
      `print(gl.isShader(vs));gl.deleteShader(vs);print(gl.isShader(vs),gl.getError());`,
    isShader:
      shader +
      `print(gl.isShader(null),gl.isShader(vs));gl.deleteShader(vs);print(gl.isShader(vs));`,
    shaderSource:
      shader +
      source +
      `print(gl.getShaderSource(vs));gl.shaderSource(vs,"changed");print(gl.getShaderSource(vs));`,
    getShaderSource:
      shader +
      `print(gl.getShaderSource(vs));` +
      source +
      `print(gl.getShaderSource(vs));`,
    getShaderInfoLog:
      shader +
      bad +
      `print(gl.getShaderInfoLog(vs)!.length>0);` +
      source +
      `gl.compileShader(vs);print(gl.getShaderInfoLog(vs));`,
    getShaderParameter:
      shader +
      source +
      `print(gl.getShaderParameter(vs,gl.SHADER_TYPE),gl.getShaderParameter(vs,gl.COMPILE_STATUS));gl.compileShader(vs);print(gl.getShaderParameter(vs,gl.COMPILE_STATUS));`,
    compileShader:
      shader +
      bad +
      `print(gl.getShaderParameter(vs,gl.COMPILE_STATUS));` +
      source +
      `gl.compileShader(vs);print(gl.getShaderParameter(vs,gl.COMPILE_STATUS));`,
    createProgram: `const prog=gl.createProgram();print(prog!==null,prog!==gl.createProgram(),gl.isProgram(prog));`,
    isProgram: `const prog=gl.createProgram();print(gl.isProgram(null),gl.isProgram(prog));gl.deleteProgram(prog);print(gl.isProgram(prog));`,
    deleteProgram: `const prog=gl.createProgram();print(gl.isProgram(prog));gl.deleteProgram(prog);print(gl.isProgram(prog),gl.getError());`,
    getProgramInfoLog: `const prog=gl.createProgram()!;gl.linkProgram(prog);print(gl.getProgramParameter(prog,gl.LINK_STATUS),gl.getProgramInfoLog(prog)!.length>0);`,
    enableVertexAttribArray: `gl.enableVertexAttribArray(1);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_ENABLED),gl.getVertexAttrib(2,gl.VERTEX_ATTRIB_ARRAY_ENABLED));`,
    disableVertexAttribArray: `gl.enableVertexAttribArray(1);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_ENABLED));gl.disableVertexAttribArray(1);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_ENABLED));`,
    vertexAttribPointer:
      buffer +
      `gl.vertexAttribPointer(1,2,gl.UNSIGNED_BYTE,true,8,2);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_BUFFER_BINDING)===buf,gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_SIZE),gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_NORMALIZED),gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_STRIDE));`,
    getVertexAttribOffset:
      buffer +
      `gl.vertexAttribPointer(1,2,gl.FLOAT,false,12,4);print(gl.getVertexAttribOffset(1,gl.VERTEX_ATTRIB_ARRAY_POINTER),gl.getVertexAttribOffset(2,gl.VERTEX_ATTRIB_ARRAY_POINTER));`,
    getVertexAttrib: `gl.vertexAttrib3f(1,2,3,4);print(gl.getVertexAttrib(1,gl.CURRENT_VERTEX_ATTRIB).join(),gl.getVertexAttrib(2,gl.CURRENT_VERTEX_ATTRIB).join());`
  });
  const attached = one + program("vec4", "value.x");
  group(base, attached, {
    attachShader: `print(gl.getProgramParameter(prog,gl.ATTACHED_SHADERS));gl.attachShader(prog,vs);print(gl.getError(),gl.getProgramParameter(prog,gl.ATTACHED_SHADERS));`,
    detachShader: `gl.detachShader(prog,vs);print(gl.getAttachedShaders(prog)!.length,gl.getAttachedShaders(prog)![0]===fs,gl.getError());`,
    getAttachedShaders: `const a=gl.getAttachedShaders(prog)!;print(a.length,a.includes(vs),a.includes(fs));gl.detachShader(prog,fs);print(a.length,gl.getAttachedShaders(prog)!.length);`,
    linkProgram: `print(gl.getProgramParameter(prog,gl.LINK_STATUS));gl.linkProgram(prog);print(gl.getProgramParameter(prog,gl.LINK_STATUS));`,
    bindAttribLocation: `gl.bindAttribLocation(prog,3,"position");gl.linkProgram(prog);print(gl.getAttribLocation(prog,"position"));`,
    getProgramParameter:
      link +
      `print(gl.getProgramParameter(prog,gl.ACTIVE_ATTRIBUTES),gl.getProgramParameter(prog,gl.ACTIVE_UNIFORMS),gl.getProgramParameter(prog,gl.LINK_STATUS));`,
    useProgram:
      link +
      `print(gl.getParameter(gl.CURRENT_PROGRAM)===prog);gl.useProgram(null);print(gl.getParameter(gl.CURRENT_PROGRAM));`,
    validateProgram:
      link +
      `gl.validateProgram(prog);print(gl.getProgramParameter(prog,gl.VALIDATE_STATUS),gl.getError());`,
    getActiveAttrib:
      link +
      `const a=gl.getActiveAttrib(prog,0)!;print(a.name,a.size,a.type,gl.getActiveAttrib(prog,1));`,
    getActiveUniform:
      link +
      `const a=gl.getActiveUniform(prog,0)!;print(a.name,a.size,a.type,gl.getActiveUniform(prog,1));`,
    getAttribLocation:
      link +
      `print(gl.getAttribLocation(prog,"position"),gl.getAttribLocation(prog,"missing"));`,
    getUniformLocation:
      link + location + `print(loc!==null,gl.getUniformLocation(prog,"missing"));`,
    getUniform:
      link + location + fetchValue + `gl.uniform4f(loc,1,2,3,4);` + fetchValue,
    drawArrays: link + draw + `gl.drawArrays(gl.POINTS,0,1);` + pixel,
    drawElements:
      link + draw + indices + `gl.drawElements(gl.POINTS,1,gl.UNSIGNED_BYTE,0);` + pixel
  });
  const linked = attached + link;
  group(
    "WebGLActiveInfo",
    linked + "const a=gl.getActiveAttrib(prog,0)!,u=gl.getActiveUniform(prog,0)!;",
    {
      name: "print(a.name,u.name);",
      size: 'print(a.size,u.size,Reflect.set(a,"size",8),a.size);',
      type: 'print(a.type===gl.FLOAT_VEC4,u.type===gl.FLOAT_VEC4,Reflect.set(a,"type",0));',
      prototype: "print(Object.getPrototypeOf(a)===WebGLActiveInfo.prototype);"
    }
  );
  run(
    "WebGLActiveInfo",
    linked +
      "print(gl.getActiveUniform(prog,0) instanceof WebGLActiveInfo,prog instanceof WebGLActiveInfo);"
  );
  run(
    "WebGLUniformLocation",
    linked +
      location +
      "print(loc instanceof WebGLUniformLocation,prog instanceof WebGLUniformLocation);"
  );
  run(
    "WebGLUniformLocation.prototype",
    linked +
      location +
      "print(Object.getPrototypeOf(loc)===WebGLUniformLocation.prototype);"
  );
  for (let n = 1; n <= 4; n++) {
    const args = "1,2,3,4".split(",").slice(0, n).join(",");
    for (const vector of [false, true]) {
      const key = `vertexAttrib${n}f${vector ? "v" : ""}`;
      run(
        `${base}.${key}`,
        one +
          `gl.${key}(2,${vector ? `[${args}]` : args});print(gl.getVertexAttrib(2,gl.CURRENT_VERTEX_ATTRIB).join(),gl.getError());`
      );
    }
    for (const [suffix, scalar, prefix] of [
      ["f", "float", ""],
      ["i", "int", "i"],
      ["ui", "uint", "u"]
    ]) {
      const modern = suffix === "ui";
      const type = n === 1 ? scalar : `${prefix}vec${n}`;
      const setup =
        program(type, n === 1 ? "value" : "value.x", modern) + link + location;
      const method = `uniform${n}${suffix}`;
      run(
        `${modern ? second : base}.${method}`,
        (modern ? two : one) + setup + `gl.${method}(loc,${args});` + fetchValue
      );
      if (!modern) {
        run(
          `${overload}.${method}v`,
          one + setup + `gl.${method}v(loc,[${args}]);` + fetchValue
        );
      }
      run(
        `${modern ? second : overload2}.${method}v`,
        two + setup + `gl.${method}v(loc,[9,${args}],1,${n});` + fetchValue
      );
    }
  }
  for (const columns of [2, 3, 4]) {
    for (const rows of [2, 3, 4]) {
      const square = columns === rows;
      const dim = square ? `${rows}` : `${columns}x${rows}`;
      const setup = program(`mat${dim}`, "value[0][0]", !square) + link + location;
      const data = Array.from({ length: rows * columns }, (_, i) => i + 1).join(",");
      const method = `uniformMatrix${dim}fv`;
      if (square) {
        run(
          `${overload}.${method}`,
          one + setup + `gl.${method}(loc,false,[${data}]);` + fetchValue
        );
      }
      run(
        `${square ? overload2 : second}.${method}`,
        two +
          setup +
          `gl.${method}(loc,false,[0,${data}],1,${rows * columns});` +
          fetchValue
      );
    }
  }
}

function webgl2(p: Probes) {
  const { group, run } = browserProbes(p);
  const sample = `const s=gl.createSampler()!;`;
  group(second, two + sample, {
    createSampler: "print(s!==null,s!==gl.createSampler(),gl.isSampler(s));",
    deleteSampler:
      "gl.bindSampler(0,s);gl.deleteSampler(s);print(gl.isSampler(s),gl.getParameter(gl.SAMPLER_BINDING));",
    isSampler:
      "print(gl.isSampler(s),gl.isSampler(null));gl.deleteSampler(s);print(gl.isSampler(s));",
    bindSampler:
      "gl.bindSampler(0,s);print(gl.getParameter(gl.SAMPLER_BINDING)===s);gl.bindSampler(0,null);print(gl.getParameter(gl.SAMPLER_BINDING));",
    samplerParameterf:
      "gl.samplerParameterf(s,gl.TEXTURE_MIN_LOD,2.5);print(gl.getSamplerParameter(s,gl.TEXTURE_MIN_LOD),gl.getError());",
    samplerParameteri:
      "gl.samplerParameteri(s,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);print(gl.getSamplerParameter(s,gl.TEXTURE_WRAP_S),gl.getError());",
    getSamplerParameter:
      "print(gl.getSamplerParameter(s,gl.TEXTURE_MAG_FILTER));gl.samplerParameteri(s,gl.TEXTURE_MAG_FILTER,gl.NEAREST);print(gl.getSamplerParameter(s,gl.TEXTURE_MAG_FILTER));"
  });
  const begin = `gl.beginQuery(gl.ANY_SAMPLES_PASSED,q);`;
  const end = `gl.endQuery(gl.ANY_SAMPLES_PASSED);`;
  const current = `print(gl.getQuery(gl.ANY_SAMPLES_PASSED,gl.CURRENT_QUERY)===q,gl.getError());`;
  group(second, two + "const q=gl.createQuery()!;", {
    createQuery: `print(q!==null,q!==gl.createQuery());` + begin + current + end,
    beginQuery: current + begin + current + end,
    endQuery: begin + current + end + current,
    getQuery:
      begin +
      current +
      `print(gl.getQuery(gl.TRANSFORM_FEEDBACK_PRIMITIVES_WRITTEN,gl.CURRENT_QUERY));` +
      end,
    getQueryParameter:
      begin +
      end +
      `print(typeof gl.getQueryParameter(q,gl.QUERY_RESULT_AVAILABLE),gl.getError());gl.getQueryParameter(q,0);print(gl.getError());`,
    isQuery:
      `print(gl.isQuery(q));` + begin + end + `print(gl.isQuery(q),gl.isQuery(null));`,
    deleteQuery:
      begin + end + `print(gl.isQuery(q));gl.deleteQuery(q);print(gl.isQuery(q));`
  });
  group(second, two + "const sync=gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE,0)!;", {
    fenceSync: `print(gl.isSync(sync),gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE,1),gl.getError());`,
    isSync: `print(gl.isSync(sync),gl.isSync(null));gl.deleteSync(sync);print(gl.isSync(sync));`,
    deleteSync: `gl.deleteSync(sync);print(gl.isSync(sync),gl.getError());`,
    getSyncParameter: `print(gl.getSyncParameter(sync,gl.OBJECT_TYPE),gl.getSyncParameter(sync,gl.SYNC_CONDITION),gl.getSyncParameter(sync,gl.SYNC_FLAGS));`,
    waitSync: `gl.waitSync(sync,0,gl.TIMEOUT_IGNORED);print(gl.getError());gl.waitSync(sync,0,0);print(gl.getError());`,
    clientWaitSync: `const status=gl.clientWaitSync(sync,0,0);print(status===gl.TIMEOUT_EXPIRED||status===gl.ALREADY_SIGNALED||status===gl.CONDITION_SATISFIED,gl.getError());print(gl.clientWaitSync(sync,2,0),gl.getError());`
  });
  const ubo = `const u=gl.createBuffer();gl.bindBuffer(gl.UNIFORM_BUFFER,u);gl.bufferData(gl.UNIFORM_BUFFER,128,gl.STATIC_DRAW);`;
  group(second, two, {
    getBufferSubData: buffer + storage + read,
    copyBufferSubData:
      buffer +
      storage +
      `const src=gl.createBuffer();gl.bindBuffer(gl.COPY_READ_BUFFER,src);gl.bufferData(gl.COPY_READ_BUFFER,new Uint8Array([33,44]),gl.STATIC_DRAW);gl.copyBufferSubData(gl.COPY_READ_BUFFER,gl.ARRAY_BUFFER,0,1,2);` +
      read,
    bindBufferBase:
      ubo +
      `gl.bindBufferBase(gl.UNIFORM_BUFFER,2,u);print(gl.getIndexedParameter(gl.UNIFORM_BUFFER_BINDING,2)===u,gl.getIndexedParameter(gl.UNIFORM_BUFFER_BINDING,1));`,
    bindBufferRange:
      ubo +
      `gl.bindBufferRange(gl.UNIFORM_BUFFER,1,u,0,32);print(gl.getIndexedParameter(gl.UNIFORM_BUFFER_BINDING,1)===u,gl.getIndexedParameter(gl.UNIFORM_BUFFER_SIZE,1),gl.getError());`,
    getIndexedParameter:
      ubo +
      `gl.bindBufferRange(gl.UNIFORM_BUFFER,0,u,0,64);print(gl.getIndexedParameter(gl.UNIFORM_BUFFER_SIZE,0),gl.getIndexedParameter(gl.UNIFORM_BUFFER_SIZE,1));`,
    vertexAttribDivisor: `gl.vertexAttribDivisor(1,3);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_DIVISOR),gl.getVertexAttrib(0,gl.VERTEX_ATTRIB_ARRAY_DIVISOR));`,
    vertexAttribIPointer:
      buffer +
      `gl.vertexAttribIPointer(1,3,gl.INT,16,4);print(gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_INTEGER),gl.getVertexAttrib(1,gl.VERTEX_ATTRIB_ARRAY_SIZE),gl.getVertexAttribOffset(1,gl.VERTEX_ATTRIB_ARRAY_POINTER));`,
    clearBufferfv: `gl.clearBufferfv(gl.COLOR,0,[0,1,0,1]);` + pixel,
    clearBufferfi: `gl.clearBufferfi(gl.DEPTH_STENCIL,0,0.5,12);print(gl.getError());gl.clearBufferfi(gl.COLOR,0,0.5,12);print(gl.getError());`,
    readBuffer: `gl.readBuffer(gl.NONE);print(gl.getParameter(gl.READ_BUFFER));gl.readBuffer(gl.BACK);print(gl.getParameter(gl.READ_BUFFER));`,
    drawBuffers: `gl.drawBuffers([gl.NONE]);print(gl.getParameter(gl.DRAW_BUFFER0));gl.drawBuffers([gl.BACK]);print(gl.getParameter(gl.DRAW_BUFFER0));`,
    renderbufferStorageMultisample:
      renderbuffer +
      `gl.renderbufferStorageMultisample(gl.RENDERBUFFER,1,gl.RGBA8,2,2);print(gl.getRenderbufferParameter(gl.RENDERBUFFER,gl.RENDERBUFFER_SAMPLES)>=1,gl.getError());`,
    getInternalformatParameter: `const sizes=gl.getInternalformatParameter(gl.RENDERBUFFER,gl.RGBA8,gl.SAMPLES);print(sizes instanceof Int32Array,sizes.length>0,sizes[0]>0,gl.getError());`,
    invalidateFramebuffer: `gl.invalidateFramebuffer(gl.FRAMEBUFFER,[gl.COLOR]);print(gl.getError());gl.invalidateFramebuffer(gl.FRAMEBUFFER,[gl.COLOR_ATTACHMENT0]);print(gl.getError());`,
    invalidateSubFramebuffer: `gl.invalidateSubFramebuffer(gl.FRAMEBUFFER,[gl.COLOR],0,0,1,1);print(gl.getError());gl.invalidateSubFramebuffer(gl.FRAMEBUFFER,[gl.COLOR],0,0,-1,1);print(gl.getError());`,
    blitFramebuffer:
      texture +
      image +
      framebuffer +
      attach +
      red +
      `gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,null);gl.blitFramebuffer(0,0,2,2,0,0,2,2,gl.COLOR_BUFFER_BIT,gl.NEAREST);gl.bindFramebuffer(gl.READ_FRAMEBUFFER,null);` +
      pixel,
    texStorage2D:
      texture +
      `gl.texStorage2D(gl.TEXTURE_2D,2,gl.RGBA8,2,2);print(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_IMMUTABLE_FORMAT),gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_IMMUTABLE_LEVELS));`
  });
  for (const suffix of ["i", "iv", "ui", "uiv"]) {
    const key = "vertexAttribI4" + suffix;
    const args = suffix.startsWith("u") ? "1,2,3,4" : "-1,2,-3,4";
    run(
      `${second}.${key}`,
      two +
        `gl.${key}(1,${suffix.endsWith("v") ? "[" + args + "]" : args});print(gl.getVertexAttrib(1,gl.CURRENT_VERTEX_ATTRIB).join(),gl.getError());`
    );
  }
  for (const signed of [true, false]) {
    const kind = signed ? "i" : "ui";
    run(
      `${second}.clearBuffer${kind}v`,
      two +
        texture +
        `gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8${kind.toUpperCase()},2,2);` +
        framebuffer +
        attach +
        `gl.clearBuffer${kind}v(gl.COLOR,0,[${signed ? -3 : 3},2,1,4]);const dst=new ${signed ? "Int" : "Uint"}32Array(4);gl.readPixels(0,0,1,1,gl.RGBA_INTEGER,gl.${signed ? "INT" : "UNSIGNED_INT"},dst);print(dst.join(),gl.getError());`
    );
  }
  const tex3 = `const tex=gl.createTexture();gl.bindTexture(gl.TEXTURE_3D,tex);`;
  const storage3 = `gl.texStorage3D(gl.TEXTURE_3D,1,gl.RGBA8,1,1,2);`;
  const layer =
    framebuffer +
    `gl.framebufferTextureLayer(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,tex,0,1);`;
  group(second, two + tex3, {
    framebufferTextureLayer:
      storage3 +
      layer +
      `print(gl.getFramebufferAttachmentParameter(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.FRAMEBUFFER_ATTACHMENT_TEXTURE_LAYER),gl.checkFramebufferStatus(gl.FRAMEBUFFER));`,
    texStorage3D:
      storage3 +
      `print(gl.getTexParameter(gl.TEXTURE_3D,gl.TEXTURE_IMMUTABLE_FORMAT),gl.getTexParameter(gl.TEXTURE_3D,gl.TEXTURE_IMMUTABLE_LEVELS));`,
    texImage3D:
      `gl.texImage3D(gl.TEXTURE_3D,0,gl.RGBA8,1,1,2,0,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array([0,0,0,0,12,45,67,255]));` +
      layer +
      pixel,
    texSubImage3D:
      storage3 +
      `gl.texSubImage3D(gl.TEXTURE_3D,0,0,0,1,1,1,1,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array([23,54,76,255]));` +
      layer +
      pixel,
    copyTexSubImage3D:
      storage3 +
      red +
      `gl.copyTexSubImage3D(gl.TEXTURE_3D,0,0,0,1,0,0,1,1);` +
      layer +
      pixel,
    compressedTexImage3D: `gl.compressedTexImage3D(gl.TEXTURE_3D,0,gl.RGBA,1,1,2,0,new Uint8Array(8));print(gl.getError(),gl.getError());`,
    compressedTexSubImage3D:
      storage3 +
      `gl.compressedTexSubImage3D(gl.TEXTURE_3D,0,0,0,0,1,1,2,gl.RGBA,new Uint8Array(8));print(gl.getError(),gl.getError());`
  });
  const modern = two + program("vec4", "value.x", true) + link;
  group(second, modern, {
    drawArraysInstanced: draw + `gl.drawArraysInstanced(gl.POINTS,0,1,2);` + pixel,
    drawElementsInstanced:
      draw +
      indices +
      `gl.drawElementsInstanced(gl.POINTS,1,gl.UNSIGNED_BYTE,0,2);` +
      pixel,
    drawRangeElements:
      draw +
      indices +
      `gl.drawRangeElements(gl.POINTS,0,0,1,gl.UNSIGNED_BYTE,0);` +
      pixel,
    getFragDataLocation: `print(gl.getFragDataLocation(prog,"color"),gl.getFragDataLocation(prog,"missing"));`,
    getUniformIndices: `print(Array.from(gl.getUniformIndices(prog,["value","missing"])!).join());`,
    getActiveUniforms: `print(gl.getActiveUniforms(prog,[0],gl.UNIFORM_TYPE).join(),gl.getActiveUniforms(prog,[0],gl.UNIFORM_SIZE).join());`
  });
  const block =
    two +
    program("vec4", "value.x", true).replace(
      "uniform vec4 value;",
      "layout(std140) uniform Params { vec4 value; };"
    ) +
    link +
    `const index=gl.getUniformBlockIndex(prog,"Params");`;
  group(second, block, {
    getUniformBlockIndex: `print(index,gl.getUniformBlockIndex(prog,"absent"));`,
    getActiveUniformBlockName: `print(gl.getActiveUniformBlockName(prog,index),gl.getError());`,
    getActiveUniformBlockParameter: `print(gl.getActiveUniformBlockParameter(prog,index,gl.UNIFORM_BLOCK_DATA_SIZE),gl.getActiveUniformBlockParameter(prog,index,gl.UNIFORM_BLOCK_ACTIVE_UNIFORMS));`,
    uniformBlockBinding: `gl.uniformBlockBinding(prog,index,2);print(gl.getActiveUniformBlockParameter(prog,index,gl.UNIFORM_BLOCK_BINDING),gl.getError());`
  });
  const feedback =
    two +
    program("vec4", "value.x", true) +
    `gl.transformFeedbackVaryings(prog,["gl_Position"],gl.INTERLEAVED_ATTRIBS);` +
    link;
  const active = `const b=gl.createBuffer();gl.bindBuffer(gl.TRANSFORM_FEEDBACK_BUFFER,b);gl.bufferData(gl.TRANSFORM_FEEDBACK_BUFFER,64,gl.STREAM_READ);gl.bindBufferBase(gl.TRANSFORM_FEEDBACK_BUFFER,0,b);gl.beginTransformFeedback(gl.POINTS);`;
  const state = `print(gl.getParameter(gl.TRANSFORM_FEEDBACK_ACTIVE),gl.getParameter(gl.TRANSFORM_FEEDBACK_PAUSED),gl.getError());`;
  group(second, feedback, {
    transformFeedbackVaryings: `print(gl.getProgramParameter(prog,gl.TRANSFORM_FEEDBACK_VARYINGS),gl.getProgramParameter(prog,gl.TRANSFORM_FEEDBACK_BUFFER_MODE));`,
    getTransformFeedbackVarying: `const v=gl.getTransformFeedbackVarying(prog,0)!;print(v.name,v.type,v.size);`,
    beginTransformFeedback: state + active + state + `gl.endTransformFeedback();`,
    endTransformFeedback: active + state + `gl.endTransformFeedback();` + state,
    pauseTransformFeedback:
      active + `gl.pauseTransformFeedback();` + state + `gl.endTransformFeedback();`,
    resumeTransformFeedback:
      active +
      `gl.pauseTransformFeedback();` +
      state +
      `gl.resumeTransformFeedback();` +
      state +
      `gl.endTransformFeedback();`
  });
}
