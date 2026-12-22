#include "../../../src/ui/text_input.h"
#include "../../../src/ui/range.h"
#include "../../../src/ui/gauge.h"
#include "../../../src/ui/tree.h"
#include "../../../src/elements.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  TAG_NONE,

#define X(name, kind, margin, padding, size) TAG_##name,
  ELEMENTS(X)
#undef X
};

static void attr(Node *node, int key, const char *value) {
  node->sem[node->nsem++] = (SemAttr){.key = key, .type = SEM_STRING, .str = value};
}

static int gauge_case(const char *id) {
  Node node = {0};
  if (!strcmp(id, "progress-indeterminate")) {
    return ui_gauge_model(&node, GAUGE_PROGRESS).position == -1;
  }
  if (!strcmp(id, "progress-limits")) {
    attr(&node, SEM_MAX, "-5");
    attr(&node, SEM_VALUE, "3");
    GaugeModel gauge = ui_gauge_model(&node, GAUGE_PROGRESS);
    return gauge.max == 1 && gauge.value == 1 && gauge.position == 1;
  }
  if (!strcmp(id, "progress-invalid-value")) {
    attr(&node, SEM_VALUE, "");
    GaugeModel gauge = ui_gauge_model(&node, GAUGE_PROGRESS);
    return gauge.position == 0 && gauge.value == 0;
  }
  if (!strcmp(id, "progress-floating-prefix")) {
    attr(&node, SEM_MAX, "10e+ incomplete exponent");
    attr(&node, SEM_VALUE, " \t+2.5 remaining");
    GaugeModel gauge = ui_gauge_model(&node, GAUGE_PROGRESS);
    return gauge.max == 10 && gauge.position == .25;
  }
  if (!strcmp(id, "meter-minimum")) {
    attr(&node, SEM_MIN, "-4");
    attr(&node, SEM_VALUE, "-9");
    GaugeModel g = ui_gauge_model(&node, GAUGE_METER);
    return g.min == -4 && g.max == 1 && g.value == -4 && g.position == 0;
  }
  if (!strcmp(id, "meter-low-limit")) {
    attr(&node, SEM_MIN, "-2");
    attr(&node, SEM_LOW, "-99");
    GaugeModel g = ui_gauge_model(&node, GAUGE_METER);
    return g.low == -2 && g.high == 1;
  }
  if (!strcmp(id, "meter-value-position")) {
    attr(&node, SEM_MIN, "2");
    attr(&node, SEM_MAX, "6");
    attr(&node, SEM_VALUE, "5");
    GaugeModel g = ui_gauge_model(&node, GAUGE_METER);
    return g.value == 5 && g.position == 0.75;
  }
  if (!strcmp(id, "meter-reversed")) {
    attr(&node, SEM_MIN, "2");
    attr(&node, SEM_MAX, "1");
    GaugeModel gauge = ui_gauge_model(&node, GAUGE_METER);
    return gauge.min == 2 && gauge.max == 2 && gauge.value == 2 && gauge.low == 2 &&
           gauge.high == 2 && gauge.optimum == 2 && gauge.position == 0;
  }
  if (!strcmp(id, "meter-boundaries")) {
    attr(&node, SEM_MIN, "-5");
    attr(&node, SEM_MAX, "5");
    attr(&node, SEM_LOW, "3");
    attr(&node, SEM_HIGH, "-3");
    attr(&node, SEM_OPTIMUM, "99");
    GaugeModel gauge = ui_gauge_model(&node, GAUGE_METER);
    return gauge.low == 3 && gauge.high == 3 && gauge.optimum == 5 &&
           gauge.position == .5 && gauge.region == GAUGE_POOR;
  }
  if (!strcmp(id, "meter-regions")) {
    attr(&node, SEM_LOW, ".25");
    attr(&node, SEM_HIGH, ".75");
    attr(&node, SEM_OPTIMUM, ".9");
    attr(&node, SEM_VALUE, ".75");
    int pass = ui_gauge_model(&node, GAUGE_METER).region == GAUGE_OPTIMUM;
    node.sem[3].str = ".25";
    pass &= ui_gauge_model(&node, GAUGE_METER).region == GAUGE_SUBOPTIMAL;
    node.sem[3].str = ".125";
    pass &= ui_gauge_model(&node, GAUGE_METER).region == GAUGE_POOR;
    node.sem[2].str = ".25";
    pass &= ui_gauge_model(&node, GAUGE_METER).region == GAUGE_SUBOPTIMAL;
    node.sem[2].str = ".125";
    pass &= ui_gauge_model(&node, GAUGE_METER).region == GAUGE_OPTIMUM;
    return pass;
  }
  if (!strcmp(id, "meter-large")) {
    attr(&node, SEM_MIN, "-1.7e308");
    attr(&node, SEM_MAX, "1.7e308");
    attr(&node, SEM_VALUE, "0x20");
    GaugeModel gauge = ui_gauge_model(&node, GAUGE_METER);
    return gauge.optimum == 0 && gauge.value == 0 && gauge.position == .5;
  }
  return 0;
}

static int form_case(const char *id) {
  static Bundle bundle;
  Node *nodes = bundle.node;
  if (!strcmp(id, "fieldset-legend-exception")) {
    nodes[0] = (Node){.tag = TAG_fieldset, .parent = -1, .nkids = 3};
    nodes[1] = (Node){.tag = TAG_legend, .parent = 0, .nkids = 1};
    nodes[2] = (Node){.tag = TAG_button, .parent = 1};
    nodes[3] = (Node){.tag = TAG_legend, .parent = 0, .nkids = 1};
    nodes[4] = (Node){.tag = TAG_input, .parent = 3};
    nodes[5] = (Node){.tag = TAG_fieldset, .parent = 0, .nkids = 1};
    nodes[6] = (Node){.tag = TAG_legend, .parent = 5, .nkids = 1};
    nodes[7] = (Node){.tag = TAG_textarea, .parent = 6};
    attr(&nodes[0], SEM_DISABLED, "");
    attr(&nodes[5], SEM_DISABLED, "");
    bundle.nnode = 8;
    int building = !ui_form_disabled_by_fieldset(&bundle, 2) &&
                   ui_form_disabled_by_fieldset(&bundle, 4) &&
                   ui_form_disabled_by_fieldset(&bundle, 7);
    bundle_link_children(&bundle);
    return building && !ui_form_disabled_by_fieldset(&bundle, 2) &&
           ui_form_disabled_by_fieldset(&bundle, 4) &&
           ui_form_disabled_by_fieldset(&bundle, 7);
  }

  nodes[0] = (Node){.tag = TAG_button, .parent = -1};
  nodes[1] = (Node){.tag = TAG_form, .parent = -1};
  nodes[2] = (Node){.tag = TAG_input, .parent = 1};
  nodes[3] = (Node){.tag = TAG_button, .parent = 1};
  bundle.nnode = 4;
  attr(&nodes[0], SEM_FORM, "target");
  attr(&nodes[1], SEM_ID, "target");
  if (!strncmp(id, "form-owner-", 11)) {
    static const struct {
      const char *name;
      int tag;
    } controls[] = {{"input", TAG_input},       {"select", TAG_select},
                    {"textarea", TAG_textarea}, {"fieldset", TAG_fieldset},
                    {"object", TAG_object},     {"output", TAG_output}};

    for (size_t i = 0; i < sizeof controls / sizeof *controls; i++) {
      if (strcmp(id + 11, controls[i].name)) {
        continue;
      }
      nodes[0].tag = controls[i].tag;
      nodes[3] = (Node){.tag = TAG_form, .parent = -1};
      nodes[0].parent = 3;
      int associated = ui_form_owner(&bundle, 0) == 1;
      nodes[0].sem[0].str = "missing";
      int orphaned = ui_form_owner(&bundle, 0) == -1;
      nodes[0].nsem = 0;
      return associated && orphaned && ui_form_owner(&bundle, 0) == 3;
    }
    return 0;
  }
  /* Exercise each input state as a second control, then as the initiating
     control. Submitters take priority over the count of blocking fields. */
  if (!strncmp(id, "form-state-", 11)) {
    const char *kind = id + 11;
    const char *type = strchr(kind, '-');
    if (!type) {
      return 0;
    }
    nodes[0].tag = TAG_input;
    nodes[3].tag = TAG_output;
    attr(&nodes[0], SEM_TYPE, type + 1);
    int target = ui_form_implicit_target(&bundle, 2);
    int initiator = ui_form_implicit_target(&bundle, 0);
    if (!strncmp(kind, "blocks-", 7)) {
      return target == UI_FORM_ENTER_BLOCKED && initiator == UI_FORM_ENTER_BLOCKED;
    }
    if (!strncmp(kind, "submits-", 8)) {
      return target == 0 && initiator == UI_FORM_ENTER_IGNORED;
    }
    return !strncmp(kind, "neutral-", 8) && target == 1 &&
           initiator == UI_FORM_ENTER_IGNORED;
  }
  if (!strcmp(id, "form-disabled-fieldset-button") ||
      !strcmp(id, "form-disabled-fieldset-input")) {
    int child = !strcmp(id, "form-disabled-fieldset-button") ? 0 : 2;
    nodes[4] = (Node){
        .tag = TAG_fieldset, .parent = 1, .nkids = 1, .kids = (uint16_t[]){child}};
    nodes[child].parent = 4;
    bundle.nnode = 5;
    attr(&nodes[4], SEM_DISABLED, "");
    int target = ui_form_implicit_target(&bundle, 2);
    nodes[4].nsem = 0;
    return target == (child ? UI_FORM_ENTER_IGNORED : UI_FORM_ENTER_BLOCKED) &&
           ui_form_implicit_target(&bundle, 2) == 0;
  }
  if (!strcmp(id, "form-auto-commandfor") || !strcmp(id, "form-auto-command")) {
    attr(&nodes[0], !strcmp(id, "form-auto-commandfor") ? SEM_COMMANDFOR : SEM_COMMAND,
         "");
    return !ui_form_submit_button(&bundle, 0) &&
           ui_form_implicit_target(&bundle, 2) == 3;
  }
  if (!strcmp(id, "form-invalid-type")) {
    attr(&nodes[2], SEM_TYPE, "button ");
    return ui_form_implicit_target(&bundle, 2) == 0;
  }
  if (!strcmp(id, "form-external-submitter")) {
    return ui_form_owner(&bundle, 0) == 1 && ui_form_owner(&bundle, 2) == 1 &&
           ui_form_implicit_target(&bundle, 2) == 0;
  }
  if (!strcmp(id, "form-empty-and-duplicate-id")) {
    attr(&nodes[2], SEM_FORM, "");
    attr(&nodes[0], SEM_ID, "target");
    return ui_form_owner(&bundle, 2) == -1 && ui_form_owner(&bundle, 0) == -1;
  }
  if (!strcmp(id, "form-disabled-first-submit")) {
    attr(&nodes[0], SEM_DISABLED, "disabled");
    return ui_form_implicit_target(&bundle, 2) == UI_FORM_ENTER_BLOCKED;
  }
  if (!strcmp(id, "form-blocking-input-types")) {
    nodes[0].tag = TAG_input;
    attr(&nodes[0], SEM_TYPE, "DATE");
    attr(&nodes[2], SEM_TYPE, "unrecognized-type");
    attr(&nodes[3], SEM_TYPE, "BuTtOn");
    int blocked = ui_form_implicit_target(&bundle, 2) == UI_FORM_ENTER_BLOCKED;
    nodes[0].sem[1].str = "RANGE";
    return blocked && ui_form_implicit_target(&bundle, 2) == 1;
  }
  if (!strcmp(id, "form-button-auto-command")) {
    attr(&nodes[0], SEM_COMMAND, "show-modal");
    int auto_command = ui_form_implicit_target(&bundle, 2) == 3;
    attr(&nodes[0], SEM_TYPE, "SUBMIT");
    return auto_command && ui_form_implicit_target(&bundle, 2) == 0;
  }
  return 0;
}

/* Exercise Ziran's native editor, never the host browser's HTML implementation. */
int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  TextInput input = {0};
  int pass = 0;
  if (!strcmp(argv[1], "maxlength-utf16")) {
    text_input_sync(&input, "a");
    text_input_select(&input, 1, 0);
    text_input_replace(&input, "😀b", 3);
    pass = !strcmp(input.value, "a😀");
  } else if (!strcmp(argv[1], "maxlength-replacement")) {
    text_input_sync(&input, "a😀z");
    text_input_select(&input, 1, 0);
    text_input_select(&input, 5, 1);
    text_input_replace(&input, "花x", 3);
    pass = !strcmp(input.value, "a花z");
  } else if (!strcmp(argv[1], "selection-replacement")) {
    text_input_sync(&input, "a花z");
    text_input_select(&input, 1, 0);
    text_input_select(&input, 4, 1);
    text_input_replace(&input, "x", SIZE_MAX);
    pass = !strcmp(input.value, "axz");
  } else if (!strcmp(argv[1], "selection-backward")) {
    text_input_sync(&input, "abc");
    text_input_select(&input, 3, 0);
    text_input_select(&input, 1, 1);
    text_input_replace(&input, "x", SIZE_MAX);
    pass = !strcmp(input.value, "ax");
  } else if (!strcmp(argv[1], "range-default")) {
    pass = range_model("", "", "", "", "").value == 50;
  } else if (!strcmp(argv[1], "range-invalid")) {
    const char *values[] = {"NaN", "Infinity", "0x20", "1.", "+1", " 1", "1e999"};
    pass = 1;
    for (size_t i = 0; i < sizeof values / sizeof *values; i++) {
      pass &= range_model("0", "10", "1", "", values[i]).value == 5;
    }
  } else if (!strcmp(argv[1], "range-reversed")) {
    pass = range_model("8", "2", "1", "", "10").value == 8;
  } else if (!strcmp(argv[1], "range-min")) {
    pass = range_model("2.5", "9.5", "any", "", "-10").value == 2.5;
  } else if (!strcmp(argv[1], "range-max")) {
    pass = range_model("2.5", "9.5", "any", "", "100").value == 9.5;
  } else if (!strcmp(argv[1], "range-step-tie")) {
    pass = range_model("0", "10", "3", "", "1.5").value == 3 &&
           fabs(range_model("-.5", ".5", ".2", "", "0").value - .1) < 1e-15;
  } else if (!strcmp(argv[1], "range-step-bound")) {
    pass = range_model("0", "10", "3", "", "10").value == 9 &&
           range_model("1", "7.8", ".1", "", "15.37").value == 7.8;
  } else if (!strcmp(argv[1], "range-decimal-bound")) {
    pass = range_model("3.8", "5.199999999999999", ".01", "", "11.22").value == 5.19;
  } else if (!strcmp(argv[1], "range-step-base")) {
    RangeModel r = range_model("", "", "1", "25.5", "26.4");
    pass = r.value == 26.5 && range_clamp(&r, 27.4) == 27.5;
  } else if (!strcmp(argv[1], "range-any")) {
    pass = range_model("0", "1", "AnY", "", ".125").value == .125;
  } else if (!strcmp(argv[1], "range-invalid-step")) {
    const char *steps[] = {"0", "-1", "NaN", "Infinity", "bad"};
    pass = 1;
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++) {
      pass &= range_model("0", "10", steps[i], "", "2.5").value == 3;
    }
  } else if (!strcmp(argv[1], "range-negative")) {
    pass = range_model("-10", "-2", ".5", "", "-8.25").value == -8;
  } else if (!strcmp(argv[1], "range-large")) {
    pass = range_model("1e308", "1.7e308", "any", "", "").value == 1.35e308;
  } else if (!strcmp(argv[1], "range-tiny")) {
    pass = range_model("0", "1e-199", "any", "", "1e-200").value == 1e-200;
  } else if (!strncmp(argv[1], "progress-", 9) || !strncmp(argv[1], "meter-", 6)) {
    pass = gauge_case(argv[1]);
  } else if (!strncmp(argv[1], "form-", 5) || !strncmp(argv[1], "fieldset-", 9)) {
    pass = form_case(argv[1]);
  } else {
    return 2;
  }
  text_input_dispose(&input);
  puts(pass ? "true" : "false");
  return 0;
}
