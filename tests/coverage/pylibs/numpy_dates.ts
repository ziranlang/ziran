import {
  array,
  method,
  moduleCall,
  field,
  probe,
  list,
  type Expr
} from "./expressions.ts";

const np = moduleCall("np");
const date = np("datetime64", "2024-02-29"),
  duration = np("timedelta64", 12, "h");
const text = (x: Expr) => ({ ...field(x, "_text"), py: `str(${x.py})` });
const scalar = (x: Expr, k: string) => ({ ...x, py: `${k}(${x.py})` });
export const numpyDatesCases = [
  probe("datetime64", scalar(method(date, "astype", "int64"), "int")),
  probe("timedelta64", text(duration)),
  probe("datetime_as_string", scalar(np("datetime_as_string", date, "M"), "str")),
  probe("datetime_data", list(np("datetime_data", np("dtype", "datetime64[3D]")))),
  probe("isnat", scalar(np("isnat", np("datetime64", "NaT")), "bool")),
  probe(
    "busdaycalendar",
    method(field(np("busdaycalendar", "1111001"), "weekmask"), "tolist")
  ),
  probe(
    "is_busday",
    method(np("is_busday", array("2024-02-29", "2024-03-02", "2024-03-03")), "tolist")
  ),
  probe("busday_count", scalar(np("busday_count", "2024-02-28", "2024-03-05"), "int")),
  probe("busday_offset", text(np("busday_offset", "2024-03-02", 2, "forward")))
];
