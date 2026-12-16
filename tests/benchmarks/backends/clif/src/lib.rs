//! Isolated Cranelift probe. Only the benchmark's checked adapter constructs steps.
use cranelift_codegen::ir::{
    condcodes::{FloatCC, IntCC},
    immediates::Ieee64,
    types::*,
    AbiParam, InstBuilder, MemFlags, UserFuncName,
};
use cranelift_codegen::{
    isa,
    settings::{self, Configurable},
};
use cranelift_frontend::{FunctionBuilder, FunctionBuilderContext, Variable};
use cranelift_jit::{JITBuilder, JITModule};
use cranelift_module::{default_libcall_names, FuncId, Linkage, Module};
use cranelift_object::{ObjectBuilder, ObjectModule};
use std::{
    collections::HashMap,
    error::Error,
    ffi::{c_char, CStr},
    ptr, slice,
};
use target_lexicon::Triple;

type Result<T> = std::result::Result<T, Box<dyn Error>>;

#[repr(C)]
pub struct Step {
    op: u32,
    dst: u32,
    a: u32,
    b: u32,
    c: u32,
}

fn define(module: &mut impl Module, id: u32, kind: u32, steps: &[Step]) -> Result<(FuncId, usize)> {
    let mut ctx = module.make_context();
    let ptr_type = module.target_config().pointer_type();
    if ptr_type != I64 {
        return Err("expected a 64-bit target".into());
    }
    let mut sig = module.make_signature();
    let params: &[_] = match kind {
        0 => &[F64, F64],
        1 => &[I64, F64, F64],
        2 => &[I64, I64, F64, I64],
        3 => &[I64, I64, I64, I64, I64, F64, F64],
        _ => return Err("unknown kernel signature".into()),
    };
    sig.params.extend(params.iter().copied().map(AbiParam::new));
    sig.returns.push(AbiParam::new(F64));
    let fid = module.declare_function(&format!("kernel_{id}"), Linkage::Export, &sig)?;
    ctx.func.signature = sig;
    ctx.func.name = UserFuncName::user(0, fid.as_u32());
    let mut call_sig = module.make_signature();
    call_sig
        .params
        .extend([AbiParam::new(F64), AbiParam::new(F64)]);
    call_sig.returns.push(AbiParam::new(F64));
    let mut fctx = FunctionBuilderContext::new();
    let mut f = FunctionBuilder::new(&mut ctx.func, &mut fctx);
    let scalar = f.import_signature(call_sig.clone());
    call_sig.params.insert(0, AbiParam::new(I64));
    let effect = f.import_signature(call_sig);
    let blocks: Vec<_> = steps
        .iter()
        .filter(|s| s.op == 0)
        .map(|_| f.create_block())
        .collect();
    f.append_block_params_for_function_params(blocks[0]);
    let p = f.block_params(blocks[0]).to_vec();
    let mut values = HashMap::new();
    let mut cells = HashMap::new();
    let fail = if kind == 2 {
        Some(f.create_block())
    } else {
        None
    };
    for &Step { op, dst, a, b, c } in steps {
        let v = match op {
            0 => {
                f.switch_to_block(blocks[dst as usize]);
                continue;
            }
            1 => f
                .ins()
                .f64const(Ieee64::with_bits(u64::from(a) | u64::from(b) << 32)),
            2 => p[a as usize],
            12 => f.ins().fadd(values[&a], values[&b]),
            13 => f.ins().fsub(values[&a], values[&b]),
            14 => f.ins().fmul(values[&a], values[&b]),
            19 => f.ins().fdiv(values[&a], values[&b]),
            27 => {
                let cc = match c {
                    0 => FloatCC::Equal,
                    1 => FloatCC::NotEqual,
                    10 => FloatCC::LessThan,
                    11 => FloatCC::LessThanOrEqual,
                    12 => FloatCC::GreaterThan,
                    13 => FloatCC::GreaterThanOrEqual,
                    _ => return Err("invalid comparison".into()),
                };
                f.ins().fcmp(cc, values[&a], values[&b])
            }
            28 => f.ins().fneg(values[&a]),
            29 => f.ins().icmp_imm(IntCC::Equal, values[&a], 0),
            32 => {
                let cell = Variable::from_u32(cells.len() as u32);
                cells.insert(dst, cell);
                f.declare_var(cell, F64);
                continue;
            }
            33 => f.use_var(cells[&a]),
            34 => {
                f.def_var(cells[&a], values[&b]);
                continue;
            }
            37 if kind == 1 => {
                let call = f
                    .ins()
                    .call_indirect(scalar, p[0], &[values[&a], values[&b]]);
                f.inst_results(call)[0]
            }
            42..=45 if kind == 3 => {
                let zero = f.ins().f64const(0.0);
                let x = if op == 45 { zero } else { values[&a] };
                let y = if op == 42 { values[&b] } else { zero };
                let call = f
                    .ins()
                    .call_indirect(effect, p[(op - 41) as usize], &[p[0], x, y]);
                if op == 45 {
                    f.ins()
                        .trap(cranelift_codegen::ir::TrapCode::unwrap_user(1));
                    continue;
                }
                f.inst_results(call)[0]
            }
            41 if kind == 2 => {
                // Saturation is defined even for NaN. Require an exact round trip
                // and a live bound before doing any pointer arithmetic.
                let index = f.ins().fcvt_to_uint_sat(I64, values[&a]);
                let back = f.ins().fcvt_from_uint(F64, index);
                let exact = f.ins().fcmp(FloatCC::Equal, back, values[&a]);
                let inside = f.ins().icmp(IntCC::UnsignedLessThan, index, p[1]);
                let valid = f.ins().band(exact, inside);
                let next = f.create_block();
                f.ins().brif(valid, next, &[], fail.unwrap(), &[]);
                f.switch_to_block(next);
                let addr = f.ins().iadd(p[0], index);
                let byte = f.ins().uload8(I32, MemFlags::new(), addr, 0);
                f.ins().fcvt_from_uint(F64, byte)
            }
            80 => {
                f.ins().jump(blocks[a as usize], &[]);
                continue;
            }
            81 => {
                f.ins()
                    .brif(values[&a], blocks[b as usize], &[], blocks[c as usize], &[]);
                continue;
            }
            82 => {
                f.ins().return_(&[values[&a]]);
                continue;
            }
            _ => return Err("unknown step".into()),
        };
        values.insert(dst, v);
    }
    if let Some(block) = fail {
        f.switch_to_block(block);
        let one = f.ins().iconst(I8, 1);
        f.ins().store(MemFlags::new(), one, p[3], 0);
        let zero = f.ins().f64const(0.0);
        f.ins().return_(&[zero]);
    }
    f.seal_all_blocks();
    f.finalize();
    module.define_function(fid, &mut ctx)?;
    let bytes = ctx
        .compiled_code()
        .ok_or("missing compiled code")?
        .code_buffer()
        .len();
    Ok((fid, bytes))
}

pub struct Code {
    module: JITModule,
    bytes: usize,
}

fn compile(
    id: u32,
    kind: u32,
    steps: &[Step],
    target: Option<(&str, &str)>,
    entry: &mut *const u8,
) -> Result<*mut Code> {
    let mut settings = settings::builder();
    settings.set("opt_level", "speed")?;
    settings.set("use_colocated_libcalls", "false")?;
    if let Some((triple, path)) = target {
        settings.set("is_pic", "true")?;
        let isa = isa::lookup(triple.parse().map_err(|_| "invalid target")?)?
            .finish(settings::Flags::new(settings))?;
        let mut module = ObjectModule::new(ObjectBuilder::new(
            isa,
            "zx-probe",
            default_libcall_names(),
        )?);
        define(&mut module, id, kind, steps)?;
        std::fs::write(path, module.finish().emit()?)?;
        Ok(ptr::null_mut())
    } else {
        let isa = isa::lookup(Triple::host())?.finish(settings::Flags::new(settings))?;
        let mut module = JITModule::new(JITBuilder::with_isa(isa, default_libcall_names()));
        let (fid, bytes) = define(&mut module, id, kind, steps)?;
        if bytes > 4096 {
            unsafe { module.free_memory() };
            return Err("kernel exceeds the 4 KiB machine code budget".into());
        }
        module.finalize_definitions()?;
        *entry = module.get_finalized_function(fid);
        Ok(Box::into_raw(Box::new(Code { module, bytes })))
    }
}

/// # Safety
/// The adapter owns `count` initialized steps, two valid output slots and either
/// a pair of NUL-terminated strings or two null pointers for JIT compilation.
#[no_mangle]
pub unsafe extern "C" fn probe_compile(
    id: u32,
    kind: u32,
    steps: *const Step,
    count: usize,
    triple: *const c_char,
    path: *const c_char,
    entry: *mut *const u8,
    handle: *mut *mut Code,
) -> i32 {
    if steps.is_null()
        || count == 0
        || entry.is_null()
        || handle.is_null()
        || triple.is_null() != path.is_null()
    {
        return 0;
    }
    let result = std::panic::catch_unwind(|| -> Result<*mut Code> {
        let target = if triple.is_null() {
            None
        } else {
            Some((
                CStr::from_ptr(triple).to_str()?,
                CStr::from_ptr(path).to_str()?,
            ))
        };
        compile(
            id,
            kind,
            slice::from_raw_parts(steps, count),
            target,
            &mut *entry,
        )
    });
    match result {
        Ok(Ok(module)) => {
            *handle = module;
            1
        }
        Ok(Err(e)) => {
            eprintln!("Cranelift function {id}: {e}");
            0
        }
        Err(_) => 0,
    }
}

/// # Safety
/// The handle must be live and owned by the calling adapter.
#[no_mangle]
pub unsafe extern "C" fn probe_bytes(handle: *const Code) -> usize {
    (*handle).bytes
}

/// # Safety
/// After the last call, pass the handle returned by probe_compile exactly once.
#[no_mangle]
pub unsafe extern "C" fn probe_release(handle: *mut Code) {
    if !handle.is_null() {
        Box::from_raw(handle).module.free_memory();
    }
}
