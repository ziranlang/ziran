// Reports about what a page may not do: ReportingObserver.
const LIMIT = 100;
const seen = [];
const active = new Set();

/** A report, or the body of one, with the members in ORDER. */
class ReportPart {
  toJSON() {
    const { order, ...values } = own(this, "report");
    return Object.fromEntries(order.map((name) => [name, values[name]]));
  }
}

class PermissionsPolicyViolationReportBody extends ReportPart {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
}

class Report extends ReportPart {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
}
const BODY = [
  "sourceFile",
  "lineNumber",
  "columnNumber",
  "featureId",
  "disposition",
  "message"
];
readable(PermissionsPolicyViolationReportBody, "report", ...BODY);
readable(Report, "report", "type", "url", "body");

class ReportingObserver {
  constructor(callback, options) {
    if (typeof callback !== "function") {
      throw new TypeError("parameter 1 is not of type 'Function'.");
    }
    const { buffered, types } = dictionary(options, "options");
    states.set(this, {
      kind: "observer",
      callback,
      buffered: !!buffered,
      types: types === undefined ? null : [...types].map(String),
      queue: []
    });
  }
  observe() {
    const state = own(this, "observer");
    if (active.has(this)) {
      return;
    }
    active.add(this);
    if (state.buffered) {
      state.buffered = false;
      for (const report of seen) {
        add(this, report);
      }
    }
  }
  disconnect() {
    own(this, "observer");
    active.delete(this);
  }
  takeRecords() {
    return own(this, "observer").queue.splice(0);
  }
}

function add(observer, report) {
  const state = own(observer, "observer");
  if (state.types && !state.types.includes(report.type)) {
    return;
  }
  state.queue.push(report);
  if (state.queue.length === 1) {
    task(() => {
      const reports = state.queue.splice(0);
      if (reports.length) {
        state.callback.call(observer, reports, observer);
      }
    });
  }
}

web({ PermissionsPolicyViolationReportBody, Report });

return web({
  ReportingObserver,
  /** The engine refused FEATURE, because of the policy of the page. */
  _refused(feature) {
    const body = make(PermissionsPolicyViolationReportBody, {
      kind: "report",
      order: BODY,
      sourceFile: null,
      lineNumber: null,
      columnNumber: null,
      featureId: feature,
      disposition: "enforce",
      message: `Permissions policy violation: ${feature} is not allowed in this document.`
    });
    const report = make(Report, {
      kind: "report",
      order: ["type", "url", "body"],
      type: "permissions-policy-violation",
      url: document.URL,
      body
    });
    seen.push(report);
    if (seen.length > LIMIT) {
      seen.shift();
    }
    for (const observer of active) {
      add(observer, report);
    }
  }
});
