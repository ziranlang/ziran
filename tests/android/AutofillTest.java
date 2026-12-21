package com.ziran.app;

import static org.junit.Assert.*;

import android.app.Activity;
import android.app.assist.AssistStructure;
import android.graphics.Rect;
import android.text.InputType;
import android.util.SparseArray;
import android.view.View;
import android.view.ViewStructure;
import android.view.autofill.AutofillManager;
import android.view.autofill.AutofillValue;
import java.util.ArrayList;
import java.util.Arrays;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.Implementation;
import org.robolectric.annotation.Implements;

@RunWith(RobolectricTestRunner.class)
@Config(
    sdk = {28, 34, 36}, manifest = Config.NONE, shadows = AutofillTest.Manager.class)
public class AutofillTest {
    @Implements(AutofillManager.class)
    public static class Manager {
        static final ArrayList<String> events = new ArrayList<>();
        @Implementation
        protected void notifyViewEntered(View host, int id, Rect bounds) {
            events.add("enter:" + id + ":" + bounds.width());
        }
        @Implementation
        protected void notifyViewExited(View host, int id) {
            events.add("exit:" + id);
        }
        @Implementation
        protected void notifyValueChanged(View host, int id, AutofillValue value) {
            events.add("value:" + id + ":" + value.getTextValue());
        }
        @Implementation
        protected void commit() {
            events.add("commit");
        }
        @Implementation
        protected void cancel() {
            events.add("cancel");
        }
    }

    private String[] snapshot(String serial, String focused, String username) {
        return new String[] {serial, focused, "user", username,
            "section-login username", "text", "Username", "10", "20", "100", "30",
            "pass", "dummy", "current-password", "password", "Password", "10", "60",
            "100", "30", "disabled", "", "off", "text", "", "0", "0", "20", "20"};
    }

    @Test
    public void identityFocusValuesAndExplicitCommit() {
        Activity activity = Robolectric.buildActivity(Activity.class).setup().get();
        ZxAutofill bridge = new ZxAutofill(new View(activity), (id, value) -> {});
        Manager.events.clear();
        bridge.update(snapshot("0", "user", "alice"), 2);
        int user = bridge.fields.get("user").virtualId;
        int pass = bridge.fields.get("pass").virtualId;
        assertEquals(2, bridge.fields.size());
        assertEquals(new Rect(20, 40, 220, 100), bridge.fields.get("user").bounds);
        bridge.update(snapshot("0", "pass", "bob"), 2);
        assertEquals(user, bridge.fields.get("user").virtualId);
        assertTrue(Manager.events.contains("exit:" + user));
        assertTrue(Manager.events.contains("enter:" + pass + ":200"));
        assertTrue(Manager.events.contains("value:" + user + ":bob"));
        bridge.changed("pass", "new dummy");
        assertTrue(Manager.events.contains("value:" + pass + ":new dummy"));
        assertFalse(Manager.events.contains("commit"));
        bridge.update(new String[] {"1", ""}, 2);
        assertEquals(1, java.util.Collections.frequency(Manager.events, "commit"));
        bridge.update(new String[] {"1", ""}, 2);
        assertEquals(1, java.util.Collections.frequency(Manager.events, "commit"));
        bridge.update(snapshot("1", "user", ""), 2);
        assertEquals(user, bridge.fields.get("user").virtualId);
    }

    @Test
    public void fillsSemanticFieldsAndRejectsUnknownAndNonTextValues() {
        Activity activity = Robolectric.buildActivity(Activity.class).setup().get();
        ArrayList<String> applied = new ArrayList<>();
        ZxAutofill bridge = new ZxAutofill(
            new View(activity), (id, value) -> applied.add(id + "=" + value));
        bridge.update(snapshot("0", "user", ""), 1);
        SparseArray<AutofillValue> values = new SparseArray<>();
        values.put(
            bridge.fields.get("user").virtualId, AutofillValue.forText("dummy-user"));
        values.put(bridge.fields.get("pass").virtualId,
            AutofillValue.forText("dummy-password"));
        values.put(999, AutofillValue.forText("unknown"));
        bridge.fill(values);
        assertEquals(Arrays.asList("user=dummy-user", "pass=dummy-password"), applied);
        applied.clear();
        values.clear();
        values.put(bridge.fields.get("user").virtualId, AutofillValue.forToggle(true));
        bridge.fill(values);
        assertTrue(applied.isEmpty());
        assertArrayEquals(
            new String[] {"password"}, ZxAutofill.hints("current-password"));
        assertArrayEquals(
            new String[] {"newPassword"}, ZxAutofill.hints("new-password"));
        assertArrayEquals(new String[] {"emailAddress"},
            ZxAutofill.hints("section-a shipping email"));
        assertEquals(0, ZxAutofill.hints("off").length);
    }

    @Test
    public void virtualStructureHasIdsHintsValuesBoundsAndPasswordType()
        throws Exception {
        Activity activity = Robolectric.buildActivity(Activity.class).setup().get();
        View host = new View(activity);
        ZxAutofill bridge = new ZxAutofill(host, (id, value) -> {});
        String[] revealed = snapshot("0", "pass", "alice");
        revealed[14] = "text"; // Revealing a password keeps its secret semantics.
        bridge.update(revealed, 2);
        java.lang.reflect.Constructor<AssistStructure.ViewNode> nodeConstructor =
            AssistStructure.ViewNode.class.getDeclaredConstructor();
        nodeConstructor.setAccessible(true);
        AssistStructure.ViewNode node = nodeConstructor.newInstance();
        java.lang.reflect.Constructor<?> builderConstructor =
            Class.forName("android.app.assist.AssistStructure$ViewNodeBuilder")
                .getDeclaredConstructor(AssistStructure.class,
                    AssistStructure.ViewNode.class, boolean.class);
        builderConstructor.setAccessible(true);
        ViewStructure structure = (ViewStructure) builderConstructor.newInstance(
            new AssistStructure(), node, false);
        structure.setAutofillId(host.getAutofillId());
        bridge.provide(structure);
        assertEquals(2, node.getChildCount());
        AssistStructure.ViewNode user = node.getChildAt(0), pass = node.getChildAt(1);
        assertEquals("user", user.getIdEntry());
        assertNotEquals(user.getAutofillId(), pass.getAutofillId());
        assertEquals(View.AUTOFILL_TYPE_TEXT, user.getAutofillType());
        assertArrayEquals(new String[] {"username"}, user.getAutofillHints());
        assertEquals("alice", user.getAutofillValue().getTextValue().toString());
        assertEquals(20, user.getLeft());
        assertEquals(40, user.getTop());
        assertEquals(200, user.getWidth());
        assertEquals(60, user.getHeight());
        assertArrayEquals(new String[] {"password"}, pass.getAutofillHints());
        assertEquals(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD,
            pass.getInputType());
        assertTrue(pass.isFocused());
    }

    @Test
    public void earlyProgrammaticClearRetainsSubmittedValueButCancelDoesNotSave() {
        Activity activity = Robolectric.buildActivity(Activity.class).setup().get();
        ZxAutofill bridge = new ZxAutofill(new View(activity), (id, value) -> {});
        bridge.update(snapshot("0", "pass", "alice"), 1);
        int pass = bridge.fields.get("pass").virtualId;
        bridge.changed("pass", "typed dummy");
        String[] cleared = snapshot("0", "pass", "alice");
        cleared[12] = "";
        bridge.update(cleared, 1);
        Manager.events.clear();
        bridge.update(new String[] {"1", ""}, 1);
        assertTrue(Manager.events.contains("value:" + pass + ":typed dummy"));
        assertTrue(Manager.events.contains("commit"));
        bridge.update(snapshot("1", "pass", "alice"), 1);
        Manager.events.clear();
        bridge.update(new String[] {"1", ""}, 1);
        assertTrue(Manager.events.contains("cancel"));
        assertFalse(Manager.events.contains("commit"));
    }
}
