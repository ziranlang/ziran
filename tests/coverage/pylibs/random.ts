import {
  array,
  assign,
  expr,
  field,
  index,
  invoke,
  list,
  member,
  method,
  moduleCall,
  probe,
  step,
  value,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";

const rnd = (name: string, ...args: Arg[]) =>
  invoke({ ...member("rnd", name), py: `random.${name}` }, ...args);
const stat = (name: string, ...args: Arg[]) =>
  invoke({ ...member("stat", name), py: `statistics.${name}` }, ...args);
const st = moduleCall("st");
const gen = variable("generator"),
  state = variable("snapshot"),
  pool = array(10, 20, 30, 40, 50, 60, 70),
  deck = variable("deck");

function kw(name: string, x: Arg) {
  const v = value(x);
  return { ...v, py: `${name}=${v.py}` };
}

const sampleData = array(1, 2, 2, 3, 5, 8, 13, 13),
  reg = variable("line"),
  estimator = variable("estimator");
// Compare seeded values and stream position separately. Integer results and
// state words must match exactly. Allow roundoff only in floating calculations.
function stream(instance: boolean) {
  const seed = instance ? -4294967311 : 84722;
  const setup = instance
    ? assign("generator", rnd("Random", seed))
    : step(rnd("seed", seed));
  const call = (name: string, ...args: Arg[]) =>
    instance ? method(gen, name, ...args) : rnd(name, ...args);
  const test = (name: string, x: Expr, extra: Expr[] = [], tol = 0) => ({
    ...probe(
      (instance ? "Random." : "") + name,
      x,
      [setup, ...extra],
      (instance ? "instance-" : "module-") + name + "-sequence"
    ),
    tol
  });
  const floating = (name: string, ...args: Arg[]) =>
    test(
      name,
      array(call(name, ...args), call(name, ...args), call("getrandbits", 25)),
      [],
      1e-12
    );
  const inner = index(state, 1);
  // Lua's default decimal conversion rounds 15-digit integers. Preserve the
  // complete 47-bit draw as two exact words on every execution path.
  const wide = list(st("unpack", "<II", st("pack", "<Q", call("getrandbits", 47))));
  return [
    test("random", array(call("random"), call("random")), [], 1e-14),
    test("seed", array(call("getrandbits", 27), call("randint", -300, 300)), [
      step(call("seed", 123456))
    ]),
    test("getrandbits", array(call("getrandbits", 0), call("getrandbits", 17), wide)),
    test("randbytes", list(st("unpack", "11B", call("randbytes", 11)))),
    test("randrange", array(call("randrange", 29), call("randrange", 9, -32, -3))),
    test("randint", array(call("randint", -9, 12), call("randint", 3, 7))),
    test("choice", array(call("choice", pool), call("choice", "letters"))),
    test("choices", call("choices", pool, array(0, 1, 4, 1, 2, 0, 3), kw("k", 8))),
    test("shuffle", deck, [assign("deck", pool), step(call("shuffle", deck))]),
    test("sample", call("sample", pool, 5)),
    test(
      "getstate",
      array(index(state, 0), list(inner), index(state, 2)),
      [step(call("gauss")), assign("snapshot", call("getstate"))],
      1e-12
    ),
    test(
      "setstate",
      array(variable("first"), call("gauss"), call("getrandbits", 24)),
      [
        step(call("gauss")),
        assign("snapshot", call("getstate")),
        assign("first", call("gauss")),
        step(call("seed", 99)),
        step(call("setstate", state))
      ],
      1e-12
    ),
    floating("uniform", -3.5, 8),
    floating("triangular", -5, 9, 3),
    floating("expovariate", 2.5),
    floating("gauss", 1.5, 2.25),
    floating("normalvariate", -1.5, 2),
    floating("lognormvariate", 0.5, 0.75),
    floating("paretovariate", 2.5),
    floating("weibullvariate", 4, 1.25),
    floating("vonmisesvariate", 1.4, 2.6),
    floating("gammavariate", instance ? 0.6 : 2.8, 1.2),
    floating("betavariate", 2, 3.5),
    test(
      "binomialvariate",
      array(
        call("binomialvariate", 15, 0.2),
        call("binomialvariate", 110, 0.63),
        call("binomialvariate", 1000, 0.11)
      )
    )
  ];
}

const normal = variable("normal");
const measure = (name: string, x: Expr, setup: Expr[] = []) => ({
  ...probe("statistics." + name, x, setup),
  tol: 1e-12
});

const bounded = expr(
  "0 <= bits < 2**31",
  "bits >= 0 && bits < 2147483648",
  "bits >= 0 and bits < 2147483648",
  "zx_bool(zx_number(bits)>=0 && zx_number(bits)<2147483648.0)"
);
// System entropy cannot be replayed. Compare support, degenerate cases,
// permutation invariants and the state protocol against the same CPython calls.
function systemCases() {
  const init = assign("generator", rnd("SystemRandom"));
  const call = (name: string, ...args: Arg[]) => method(gen, name, ...args);
  const check = (name: string, x: Expr, ...setup: Expr[]) =>
    probe(`SystemRandom.${name}`, x, [init, ...setup]);
  const range = (
    name: string,
    args: Arg[],
    lo: number | null,
    hi: number | null,
    exclusive = false
  ) => {
    const op = exclusive ? "<" : "<=";
    // Subtraction rejects infinities and NaN without imposing a tail cutoff.
    const test = (x: string, and = "&&") =>
      [
        lo === null ? `${x} - ${x} == 0` : `${x} >= ${lo}`,
        hi === null ? `${x} - ${x} == 0` : `${x} ${op} ${hi}`
      ].join(` ${and} `);
    return check(
      name,
      expr(
        test("draw", "and"),
        test("draw"),
        test("draw", "and"),
        `zx_bool(${test("zx_number(draw)")})`
      ),
      assign("draw", call(name, ...args))
    );
  };
  const three = array(1, 2, 3);
  // The only triple from this population with sum 6 and product 6 is a permutation.
  const permutation = expr(
    "[len(deck),deck[0]+deck[1]+deck[2],deck[0]*deck[1]*deck[2]]",
    "[deck.length,deck[0]+deck[1]+deck[2],deck[0]*deck[1]*deck[2]]",
    "table.array(#deck,deck[1]+deck[2]+deck[3],deck[1]*deck[2]*deck[3])",
    `zx_list(zx_length(deck),zx_number(zx_get(deck,0))+zx_number(zx_get(deck,1))+zx_number(zx_get(deck,2)),zx_number(zx_get(deck,0))*zx_number(zx_get(deck,1))*zx_number(zx_get(deck,2)))`
  );
  return [
    check("VERSION", field(gen, "VERSION")),
    check(
      "getrandbits",
      array(bounded, call("getrandbits", 0)),
      assign("bits", call("getrandbits", 31))
    ),
    check(
      "seed",
      expr(
        "result is None",
        "result === null",
        "result == nil",
        "zx_bool(zx_equal(result,zx_null()))"
      ),
      assign("result", call("seed", 123))
    ),
    ...["getstate", "setstate"].map((name) => {
      const set = name === "setstate";
      return check(
        name,
        variable("caught"),
        expr(
          `try:\n        generator.${name}(${set ? "None" : ""})\n    except NotImplementedError:\n        caught = NotImplementedError.__name__`,
          `let caught = ""; try { generator.${name}(${set ? "null" : ""}); } catch (e: any) { caught = e.kind; }`,
          `local ok,failure=pcall(generator.${name}${set ? ",nil" : ""});local caught=failure.kind`,
          `Value caught=zx_get(zx_get(zxv_protect(zx_call(fn(partial),zx_get(generator,"${name}")${set ? ",zx_null()" : ""})),1),"kind");`
        )
      );
    }),
    range("random", [], 0, 1, true),
    range("uniform", [-4, -1], -4, -1),
    range("triangular", [4, 9, 6], 4, 9),
    range("betavariate", [2, 3], 0, 1),
    range("binomialvariate", [20, 0.35], 0, 20),
    range("expovariate", [-2], null, 0),
    range("gammavariate", [2, 3], 0, null),
    range("paretovariate", [4], 1, null),
    range("weibullvariate", [3, 2], 0, null),
    range("vonmisesvariate", [2, 3], 0, 2 * Math.PI),
    check("gauss", call("gauss", -3, 0)),
    check("normalvariate", call("normalvariate", 7, 0)),
    check("lognormvariate", call("lognormvariate", 0, 0)),
    range("randint", [-9, -3], -9, -3),
    range("randrange", [5, 13], 5, 13, true),
    range("choice", [three], 1, 3),
    check("choices", call("choices", three, array(0, 1, 0), kw("k", 4))),
    check("sample", permutation, assign("deck", call("sample", three, 3))),
    check("shuffle", permutation, assign("deck", three), step(call("shuffle", deck))),
    check(
      "randbytes",
      expr("len(octets)", "octets.length", "#octets", "zx(zx_length(octets))"),
      assign("octets", list(st("unpack", "13B", call("randbytes", 13))))
    )
  ];
}

function statisticsMembers() {
  const init = assign("normal", stat("NormalDist", -1.5, 2.75));
  const dist = (name: string, x: Expr) => measure("NormalDist." + name, x, [init]);
  const err = variable("err"),
    create = assign("err", stat("StatisticsError", "bad sample", 42));
  return [
    ...["mean", "median", "mode", "stdev", "variance"].map((name) =>
      dist(name, field(normal, name))
    ),
    ...["cdf", "pdf", "zscore"].map((name) =>
      dist(name, array(method(normal, name, -4), method(normal, name, 2)))
    ),
    dist("inv_cdf", method(normal, "inv_cdf", 0.125)),
    dist("quantiles", method(normal, "quantiles", 7)),
    dist("samples", method(normal, "samples", 5, kw("seed", 131))),
    dist("overlap", method(normal, "overlap", stat("NormalDist", 2, 1.25))),
    measure(
      "NormalDist.from_samples",
      array(field(normal, "mean"), field(normal, "stdev")),
      [assign("normal", method(stat("NormalDist"), "from_samples", array(-5, 1, 4, 7)))]
    ),
    measure("StatisticsError.args", list(field(err, "args")), [create]),
    measure("StatisticsError.add_note", field(err, "__notes__"), [
      create,
      step(method(err, "add_note", "first")),
      step(method(err, "add_note", "second"))
    ]),
    measure(
      "StatisticsError.with_traceback",
      expr(
        "cleared is err",
        "cleared === err",
        "cleared == err",
        "zx_bool(zx_equal(cleared,err))"
      ),
      [create, assign("cleared", method(err, "with_traceback", null))]
    )
  ];
}

export const randomCases = [
  ...systemCases(),
  ...statisticsMembers(),
  probe(
    "Random",
    array(method(gen, "getrandbits", 32), method(gen, "getrandbits", 32)),
    [assign("generator", rnd("Random", 42))]
  ),
  probe(
    "Random.VERSION",
    array(field(gen, "VERSION"), index(method(gen, "getstate"), 0)),
    [assign("generator", rnd("Random", 99))]
  ),
  probe("SystemRandom", array(bounded, variable("caught")), [
    assign("generator", rnd("SystemRandom")),
    assign("bits", method(gen, "getrandbits", 31)),
    expr(
      `try:\n        generator.getstate()\n    except NotImplementedError:\n        caught = NotImplementedError.__name__`,
      `let caught = ""; try { generator.getstate(); } catch (e: any) { caught = e.kind; }`,
      `local ok,failure=pcall(generator.getstate);local caught=failure.kind`,
      `Value caught=zx_get(zx_get(zxv_protect(zx_get(generator,"getstate")),1),"kind");`
    )
  ]),
  ...["ZX café 🌿", "", "abc".repeat(40), "a".repeat(161)].map((seed, i) =>
    probe(
      "seed",
      array(rnd("getrandbits", 32), rnd("getrandbits", 32), rnd("getrandbits", 32)),
      [step(rnd("seed", seed))],
      `seed-utf8-${i}`
    )
  ),
  probe(
    "Random.seed",
    array(method(gen, "getrandbits", 32), method(gen, "getrandbits", 32)),
    [
      assign("generator", rnd("Random", 1)),
      step(method(gen, "seed", st("pack", "5B", 0, 0, 122, 255, 8)))
    ],
    "seed-binary-leading-zero"
  ),
  probe(
    "seed",
    array(rnd("getrandbits", 32), rnd("getrandbits", 32)),
    [step(rnd("seed", "legacy é", 1))],
    "seed-legacy-version-one"
  ),
  ...stream(false),
  ...stream(true),
  ...[
    "geometric_mean",
    "harmonic_mean",
    "median",
    "median_high",
    "median_low",
    "mode",
    "multimode",
    "pstdev",
    "pvariance",
    "variance"
  ].map((k) => measure(k, stat(k, sampleData))),
  probe(
    "Random.seed",
    array(method(gen, "getrandbits", 32), method(gen, "getrandbits", 32)),
    [assign("generator", rnd("Random", 15)), step(method(gen, "seed", -13.625))],
    "seed-fractional-negative"
  ),
  probe(
    "sample",
    rnd("sample", array("orange", "lemon", "lime"), 5, kw("counts", array(4, 0, 3))),
    [step(rnd("seed", 4221))],
    "sample-with-counts"
  ),
  probe(
    "choices",
    rnd(
      "choices",
      array("orange", "lemon", "lime"),
      null,
      kw("k", 9),
      kw("cum_weights", array(2, 2, 9))
    ),
    [step(rnd("seed", 4221))],
    "choices-cumulative-weights"
  ),
  probe(
    "sample",
    rnd("sample", array(...Array.from({ length: 40 }, (_, i) => i * 2)), 4),
    [step(rnd("seed", 994))],
    "sample-sparse-population"
  ),
  probe(
    "statistics.StatisticsError",
    variable("caught"),
    [
      expr(
        `try:\n        statistics.mean([])\n    except statistics.StatisticsError:\n        caught = statistics.StatisticsError.__name__`,
        `let caught = ""; try { stat.mean([]); } catch (error: any) { caught=error.kind; }`,
        `local ok,error=pcall(stat.mean, table.array());local caught=error.kind`,
        `Value caught=zx_get(zx_get(zxv_protect(zx_call(fn(partial),stat(mean),zx_array())),1),"kind");`
      )
    ],
    "statistics-error-empty-mean"
  ),
  {
    ...probe(
      "statistics.NormalDist",
      array(
        field(normal, "mean"),
        field(normal, "stdev"),
        method(normal, "quantiles", 5),
        method(normal, "samples", 3, kw("seed", 811)),
        method(normal, "overlap", stat("NormalDist", 4, 2))
      ),
      [assign("normal", method(stat("NormalDist"), "from_samples", sampleData))],
      "normal-fit-quantiles-samples-overlap"
    ),
    tol: 1e-12
  },
  ...[
    "logistic",
    "sigmoid",
    "uniform",
    "triangular",
    "epanechnikov",
    "biweight",
    "triweight",
    "cosine"
  ].map((kernel) => ({
    ...probe(
      "statistics.kde",
      array(
        invoke(stat("kde", sampleData, 2, kernel), 2.25),
        invoke(stat("kde", sampleData, 2, kernel, kw("cumulative", true)), 2.25),
        invoke(stat("kde_random", sampleData, 2, kernel, kw("seed", 923)))
      ),
      [],
      `kernel-${kernel}-pdf-cdf-draw`
    ),
    tol: 1e-12
  })),
  measure("fmean", stat("fmean", array(1, 4, 7), array(1, 2, 5))),
  measure(
    "median_grouped",
    stat("median_grouped", array(10, 20, 20, 30, 30, 30, 40), 10)
  ),
  measure(
    "quantiles",
    array(
      stat("quantiles", array(2, 7, 11), kw("n", 6)),
      stat("quantiles", array(2, 7, 11), kw("n", 6), kw("method", "inclusive")),
      stat("quantiles", array(5))
    )
  ),
  measure("covariance", stat("covariance", array(1, 2, 3, 4), array(3, 2, 7, 9))),
  measure("linear_regression", array(field(reg, "slope"), field(reg, "intercept")), [
    assign("line", stat("linear_regression", array(1, 2, 3, 4), array(3, 2, 7, 9)))
  ]),
  measure(
    "NormalDist",
    array(
      method(normal, "pdf", 2.5),
      method(normal, "cdf", 4.5),
      method(normal, "inv_cdf", 0.75),
      method(normal, "zscore", 7)
    ),
    [assign("normal", stat("NormalDist", 2, 3))]
  ),
  measure(
    "StatisticsError",
    index(field(stat("StatisticsError", "empty data"), "args"), 0)
  ),
  measure(
    "kde",
    array(
      invoke(estimator, 1.2),
      invoke(estimator, 3.7),
      invoke(stat("kde", sampleData, 2, "triangular", kw("cumulative", true)), 2.25)
    ),
    [assign("estimator", stat("kde", sampleData, 1.7))]
  ),
  measure(
    "kde_random",
    array(invoke(estimator), invoke(estimator), invoke(estimator)),
    [
      assign(
        "estimator",
        stat("kde_random", sampleData, 1.7, "normal", kw("seed", 404))
      )
    ]
  )
];
