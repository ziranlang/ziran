#include <zx.h>

static Value add_pair(double a, double b) {
  return zx(a + b);
}

int main(void) {
  Value shell_join = zx_import("../../modules/python-shlex/shlex.c", "join");
  zxv_print(zx_join("shlex: ", zx_call(shell_join, zx_list("echo", "a b"))));
  Value hsv = zx_import("../../modules/python-colorsys/colorsys.c", "rgb_to_hsv");
  Value filter = zx_import("../../modules/python-pathlib/fnmatch.c", "filter");
  Value fill = zx_import("../../modules/python-string/textwrap.c", "fill");
  zxv_print(zx_join("colorsys: ", zx_get(zx_call(hsv, 0.2, 0.4, 0.4), 0)));
  zxv_print(
      zx_join("fnmatch: ",
              zx_get(zx_call(filter, zx_list("log.txt", "image.png"), "*.txt"), 0)));
  zxv_print(zx_join("textwrap: ", zx_call(fill, "shared C99 text", 10)));
  Value re_findall = zx_import("../../modules/python-re/re.c", "findall");
  Value path_ctor = zx_import("../../modules/python-pathlib/pathlib.c", "Path");
  Value dt_ctor = zx_import("../../modules/python-datetime/datetime.c", "datetime");
  Value pack = zx_import("../../modules/python-struct/struct.c", "pack");
  Value b64enc = zx_import("../../modules/python-binascii/base64.c", "b64encode");
  Value mean = zx_import("../../modules/python-statistics/statistics.c", "mean");
  Value np_array = zx_import("../../modules/numpy/numpy.c", "array");
  Value np_matmul = zx_import("../../modules/numpy/numpy.c", "matmul");
  Value reduce = zx_import("../../modules/python-itertools/functools.c", "reduce");
  Value parser_ctor =
      zx_import("../../modules/python-argparse/argparse.c", "ArgumentParser");
  Value tk_root = zx_import("../../modules/tkinter/tkinter.c", "Tk");
  Value ttk_btn = zx_import("../../modules/tkinter/tkinter_ttk.c", "Button");

  Value nums = zx_call(re_findall, "\\d+", "port 8080 and 443");
  Value p =
      zx_method(zx_call(path_ctor, "/var/log"), "joinpath", "ziran", "server.log");
  Value dt = zx_call(dt_ctor, 2026, 12, 14, 15, 0, 0);
  Value blob = zx_call(pack, ">HI", 7, 1024);
  Value b64 = zx_call(b64enc, blob);

  Value a = zx_call(np_array, zx_list(zx_list(1.0, 2.0), zx_list(3.0, 4.0)));
  Value b = zx_call(np_array, zx_list(zx_list(2.0, 0.0), zx_list(1.0, 2.0)));
  Value prod = zx_call(np_matmul, a, b);
  Value total = zx_call(reduce, zxv_callback(add_pair), zx_list(1, 2, 3, 4));

  Value ap = zx_call(parser_ctor, "demo");
  zx_method(ap, "add_argument", "target");
  Value ns = zx_method(ap, "parse_args", zx_list("build"));

  Value root = zx_call(tk_root);
  zx_method(root, "title", "Ziran Tk");
  Value btn = zx_call(ttk_btn, root, zx_props("text", "Build"));
  zx_method(btn, "pack");
  zx_method(root, "update_idletasks");

  zxv_print(
      zx_join("re=", zx_get(nums, 0), ",", zx_get(nums, 1), " path=", zx_get(p, "stem"),
              " dt=", zx_method(dt, "isoformat"), " b64len=", zx_length(b64),
              " mean=", zx_call(mean, zx_list(2, 4, 6, 8)),
              " mat00=", zx_get(zx_get(zx_method(prod, "tolist"), 0), 0),
              " sum=", total, " target=", zx_get(ns, "target"),
              " tk=", zx_method(root, "title"), "/", zx_method(btn, "cget", "text")));
  zx_method(root, "destroy");
  return 0;
}
