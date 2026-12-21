package com.ziran.app;

import android.graphics.Rect;
import android.text.InputType;
import android.util.SparseArray;
import android.view.View;
import android.view.ViewStructure;
import android.view.autofill.AutofillManager;
import android.view.autofill.AutofillValue;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;

/** API 26+ adapter for the portable UI's semantic fields, owned by the UI thread. */
final class ZxAutofill {
    interface Input {
        void apply(String id, String value);
    }

    static final class Field {
        final int virtualId;
        final String id, autocomplete, type, hint;
        final Rect bounds;
        String value;

        Field(int virtualId, String[] snapshot, int at, float scale) {
            this.virtualId = virtualId;
            id = snapshot[at];
            value = snapshot[at + 1];
            autocomplete = snapshot[at + 2];
            type = snapshot[at + 3];
            hint = snapshot[at + 4];
            int x = Math.round(Integer.parseInt(snapshot[at + 5]) * scale);
            int y = Math.round(Integer.parseInt(snapshot[at + 6]) * scale);
            bounds = new Rect(x, y,
                x + Math.round(Integer.parseInt(snapshot[at + 7]) * scale),
                y + Math.round(Integer.parseInt(snapshot[at + 8]) * scale));
        }
    }

    private final View host;
    private final Input input;
    private final AutofillManager manager;
    private final HashMap<String, Integer> identities = new HashMap<>();
    final LinkedHashMap<String, Field> fields = new LinkedHashMap<>();
    private final HashMap<String, String> submittedValues = new HashMap<>();
    private int nextId = 1, focusedId = -1;
    private String serial;

    ZxAutofill(View host, Input input) {
        this.host = host;
        this.input = input;
        manager = host.getContext().getSystemService(AutofillManager.class);
    }

    static String[] hints(String autocomplete) {
        ArrayList<String> result = new ArrayList<>();
        for (String token : autocomplete.trim().split("\\s+")) {
            String hint;
            switch (token) {
                case "username":
                    hint = "username";
                    break;
                case "current-password":
                    hint = "password";
                    break;
                case "new-password":
                    hint = "newPassword";
                    break;
                case "email":
                    hint = "emailAddress";
                    break;
                case "name":
                    hint = "personName";
                    break;
                case "given-name":
                    hint = "personGivenName";
                    break;
                case "family-name":
                    hint = "personFamilyName";
                    break;
                case "tel":
                    hint = "phoneNumber";
                    break;
                case "street-address":
                    hint = "postalAddress";
                    break;
                case "postal-code":
                    hint = "postalCode";
                    break;
                case "cc-number":
                    hint = "creditCardNumber";
                    break;
                case "cc-exp":
                    hint = "creditCardExpirationDate";
                    break;
                case "cc-exp-month":
                    hint = "creditCardExpirationMonth";
                    break;
                case "cc-exp-year":
                    hint = "creditCardExpirationYear";
                    break;
                case "cc-csc":
                    hint = "creditCardSecurityCode";
                    break;
                default:
                    continue;
            }
            result.add(hint);
        }
        return result.toArray(new String[0]);
    }

    void update(String[] snapshot, float scale) {
        if (snapshot == null || snapshot.length < 2)
            return;
        // Commit while the submitted fields are still available to the service.
        // A click or validation attempt alone never increments this serial.
        boolean submitted = serial != null && !serial.equals(snapshot[0]);
        if (submitted && manager != null) {
            for (Field field : fields.values()) {
                String value = submittedValues.get(field.id);
                if (value != null) {
                    field.value = value;
                    manager.notifyValueChanged(
                        host, field.virtualId, AutofillValue.forText(value));
                }
            }
            manager.commit();
        }
        if (submitted)
            submittedValues.clear();
        serial = snapshot[0];
        LinkedHashMap<String, Field> previous = new LinkedHashMap<>(fields);
        fields.clear();
        for (int at = 2; at + 8 < snapshot.length; at += 9) {
            String id = snapshot[at];
            if (id.isEmpty() || snapshot[at + 2].equals("off"))
                continue;
            Integer identity = identities.get(id);
            if (identity == null) {
                identity = nextId++;
                identities.put(id, identity);
            }
            Field field = new Field(identity, snapshot, at, scale);
            fields.put(id, field);
            if (!field.value.isEmpty() || !submittedValues.containsKey(id))
                submittedValues.put(id, field.value);
            Field old = previous.get(id);
            if (old != null && !old.value.equals(field.value) && manager != null)
                manager.notifyValueChanged(
                    host, identity, AutofillValue.forText(field.value));
        }
        Field focused = fields.get(snapshot[1]);
        int nextFocus = focused == null ? -1 : focused.virtualId;
        if (focusedId != nextFocus && manager != null) {
            if (focusedId != -1)
                manager.notifyViewExited(host, focusedId);
            if (focused != null) {
                int[] location = new int[2];
                host.getLocationOnScreen(location);
                Rect screen = new Rect(focused.bounds);
                screen.offset(location[0], location[1]);
                manager.notifyViewEntered(host, nextFocus, screen);
            }
        }
        focusedId = nextFocus;
        if (fields.isEmpty()) {
            if (!submitted && !previous.isEmpty() && manager != null)
                manager.cancel();
            submittedValues.clear();
        }
    }

    void changed(String id, CharSequence value) {
        Field field = fields.get(id);
        if (field == null || field.value.contentEquals(value))
            return;
        field.value = value.toString();
        submittedValues.put(id, field.value);
        if (manager != null)
            manager.notifyValueChanged(
                host, field.virtualId, AutofillValue.forText(value));
    }

    void provide(ViewStructure structure) {
        structure.setClassName(host.getClass().getName());
        structure.setChildCount(fields.size());
        int index = 0;
        for (Field field : fields.values()) {
            ViewStructure child = structure.newChild(index++);
            child.setAutofillId(structure.getAutofillId(), field.virtualId);
            child.setId(
                field.virtualId, host.getContext().getPackageName(), null, field.id);
            child.setClassName("android.widget.EditText");
            child.setAutofillType(View.AUTOFILL_TYPE_TEXT);
            child.setAutofillHints(hints(field.autocomplete));
            child.setAutofillValue(AutofillValue.forText(field.value));
            boolean secret = field.type.equals("password")
                || field.autocomplete.contains("current-password")
                || field.autocomplete.contains("new-password");
            child.setInputType(InputType.TYPE_CLASS_TEXT
                | (secret ? InputType.TYPE_TEXT_VARIATION_PASSWORD : 0));
            child.setDataIsSensitive(true);
            child.setHint(field.hint);
            child.setEnabled(true);
            child.setFocusable(true);
            child.setFocused(field.virtualId == focusedId);
            child.setVisibility(View.VISIBLE);
            child.setDimens(field.bounds.left, field.bounds.top, 0, 0,
                field.bounds.width(), field.bounds.height());
        }
    }

    void fill(SparseArray<AutofillValue> values) {
        // Each input event can rebuild the tree; the portable layer revalidates
        // semantic identity and editability for every value in this batch.
        for (Field field : new ArrayList<>(fields.values())) {
            AutofillValue value = values.get(field.virtualId);
            if (value != null && value.isText()) {
                changed(field.id, value.getTextValue());
                input.apply(field.id, value.getTextValue().toString());
            }
        }
    }
}
