// Shared React Native host for the MUI controls exercised by Werkzeug.
import { Children, cloneElement, type ReactNode, type ReactElement } from "react";
import {
  View,
  ScrollView,
  Text,
  TextInput,
  Pressable,
  StyleSheet,
  type TextStyle
} from "react-native";

const row = { flexDirection: "row", alignItems: "center" } as const;
const grow = { flex: 1, minWidth: 0 };
const accent = "#008477";
const secondary = "#5e6061";
const edge = { borderBottomWidth: StyleSheet.hairlineWidth, borderColor: "#d9dcdd" };
const styles = StyleSheet.create({
  "tm-root": grow,
  "tm-grow": grow,
  "tm-table": grow,
  "tm-line": row,
  "tm-gauge": grow,
  "tm-bar": { ...row, paddingHorizontal: 14, paddingTop: 8, paddingBottom: 4, gap: 4 },
  "tm-tabs": { ...row, ...edge, marginHorizontal: 12, marginTop: 4 },
  "tm-gauges": { ...row, padding: 16, gap: 20 },
  "tm-caption": { fontSize: 12, color: secondary },
  "tm-reading": { fontSize: 22, lineHeight: 30, fontWeight: "500" },
  "tm-track": {
    height: 4,
    borderRadius: 2,
    marginTop: 6,
    backgroundColor: "#dce0e2",
    overflow: "hidden"
  },
  "tm-search": { ...row, gap: 12, paddingHorizontal: 14, paddingBottom: 12 },
  "tm-app-search": { paddingTop: 12 },
  "tm-columns": { ...row, paddingHorizontal: 14, backgroundColor: "#f0f1f2" },
  "tm-heading": { ...row, minHeight: 40 },
  "tm-item": { ...row, ...edge, height: 48, paddingHorizontal: 14 },
  "tm-app": {
    height: 60,
    flexDirection: "column",
    alignItems: "flex-start",
    justifyContent: "center",
    gap: 2
  },
  "tm-name": { fontSize: 14, fontWeight: "500" },
  "tm-Name": grow,
  "tm-PID": {
    width: 50,
    textAlign: "right",
    justifyContent: "flex-end",
    fontSize: 12,
    color: secondary
  },
  "tm-State": {
    width: 78,
    textAlign: "right",
    justifyContent: "flex-end",
    fontSize: 12,
    color: secondary
  },
  "tm-Memory": { width: 80, textAlign: "right", justifyContent: "flex-end" },
  "tm-footer": {
    ...row,
    justifyContent: "space-between",
    paddingHorizontal: 8,
    paddingVertical: 4,
    borderTopWidth: StyleSheet.hairlineWidth,
    borderColor: "#aaa"
  },
  "tm-active": { backgroundColor: "#c1e7e2" },
  "tm-details": {
    paddingHorizontal: 16,
    paddingVertical: 8,
    backgroundColor: "#f1f2f3",
    gap: 5
  },
  "tm-title": { ...grow, fontSize: 16, fontWeight: "500" },
  "tm-history": { gap: 8 },
  "tm-chart": {
    ...row,
    alignItems: "flex-end",
    justifyContent: "flex-end",
    backgroundColor: "#eee",
    height: 100,
    gap: 1
  },
  "tm-empty": { padding: 14, color: secondary },
  "tm-status": { padding: 12, color: secondary },
  "calc-panel": { flex: 1, width: "100%", maxWidth: 460, alignSelf: "center", gap: 10 },
  "calc-display": { paddingHorizontal: 8, paddingTop: 16, paddingBottom: 8 },
  "calc-display-row": {
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "space-between",
    gap: 8,
    marginTop: 6,
    minHeight: 28
  },
  "calc-pad": { flex: 1, gap: 8 },
  "calc-row": { flex: 1, minHeight: 34, maxHeight: 72, flexDirection: "row", gap: 8 },
  "werk-tabs": {
    flexDirection: "row",
    gap: 4,
    padding: 4,
    backgroundColor: "#f0f3f5",
    borderRadius: 24
  },
  "calc-key": {
    flex: 1,
    minHeight: 36,
    borderRadius: 32,
    padding: 4,
    backgroundColor: "#f0f3f5"
  },
  "calc-operation": { backgroundColor: "#e3f2fd" },
  "calc-active": { backgroundColor: "#1976d2" },
  "calc-clear": { backgroundColor: "#ffebee" },
  "calc-wide": { flex: 2.15 },
  "calc-angle": {
    width: 64,
    minHeight: 28,
    borderRadius: 16,
    backgroundColor: "#f0f3f5"
  },
  "calc-expression": {
    textAlign: "right",
    fontSize: 40,
    lineHeight: 50,
    color: "#17212b"
  },
  "calc-status": { flex: 1, textAlign: "right", color: "#b02d3b" },
  "cl-blue": { backgroundColor: "#101b2c" },
  "cl-green": { backgroundColor: "#142823" },
  "cl-local": { alignItems: "center", gap: 12, paddingVertical: 46 },
  "cl-dial": {
    flexDirection: "row",
    alignItems: "baseline",
    justifyContent: "center",
    gap: 8,
    width: "100%"
  },
  "cl-big": { fontSize: 60, color: "#fff9f6" },
  "cl-next": { width: "100%", minHeight: 36 },
  "cl-next-text": { color: "#fff9f6", fontSize: 17, textAlign: "center" },
  "cl-zone": {
    ...row,
    justifyContent: "space-between",
    minHeight: 62,
    borderTopWidth: 1,
    borderColor: "#50453f"
  },
  "cl-world": { fontSize: 25, color: "#fff9f6" },
  "cl-start": {
    width: 68,
    height: 68,
    borderRadius: 34,
    backgroundColor: "#cf854d",
    alignItems: "center",
    justifyContent: "center"
  },
  "cl-start-text": { fontSize: 24, color: "#fff9f6" },
  "cl-menu": {
    position: "absolute",
    top: 48,
    right: 12,
    backgroundColor: "#432b1d",
    borderRadius: 16,
    width: 194,
    padding: 12
  },
  "cl-settings": { flex: 1, backgroundColor: "#211b18", paddingTop: 14 },
  "cl-stack": { flexShrink: 1, gap: 5 },
  "cl-setting": {
    flexDirection: "row",
    alignItems: "center",
    gap: 12,
    paddingVertical: 12,
    minHeight: 64,
    justifyContent: "space-between"
  },
  "cl-section": { color: "#cf854d", fontSize: 15, paddingTop: 20, paddingBottom: 10 },
  "cl-panel": {
    flex: 1,
    width: "100%",
    backgroundColor: "#211b18"
  },
  "cl-body": {
    flex: 1,
    minHeight: 0
  },
  "cl-scroll": {
    flex: 1,
    minHeight: 0,
    paddingLeft: 18,
    paddingRight: 18
  },
  "cl-toolbar": {
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "flex-end",
    height: 56,
    paddingRight: 6
  },
  "cl-row": {
    flexDirection: "row",
    alignItems: "center",
    gap: 10
  },
  "cl-time": {
    flexDirection: "row",
    alignItems: "baseline",
    gap: 6
  },
  "cl-end": {
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "flex-end",
    gap: 10
  },
  "cl-controls": {
    height: 106,
    width: "100%",
    flexDirection: "row",
    alignItems: "center",
    gap: 14,
    justifyContent: "center"
  },
  "cl-nav": {
    flexDirection: "row",
    alignItems: "center",
    backgroundColor: "#432b1d",
    height: 76
  },
  "cl-add-row": {
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "flex-end",
    padding: 16
  },
  "cl-days": {
    flexDirection: "row",
    alignItems: "center",
    justifyContent: "space-between"
  },
  "cl-record": {
    paddingTop: 10,
    paddingBottom: 14
  },
  "cl-open": {
    flex: 1,
    alignItems: "flex-start",
    minWidth: 0
  },
  "cl-face": {
    flex: 1,
    justifyContent: "center",
    alignItems: "center",
    gap: 26,
    paddingBottom: 46
  },
  "cl-display": {
    fontSize: 58,
    textAlign: "center",
    color: "#fff9f6"
  },
  "cl-date": {
    fontSize: 17,
    textAlign: "center",
    color: "#d5c4b9"
  },
  "cl-empty": {
    fontSize: 17,
    textAlign: "center",
    color: "#d5c4b9",
    marginTop: 110
  },
  "cl-digits": {
    fontSize: 47,
    color: "#fff9f6"
  },
  "cl-period": {
    fontSize: 21,
    color: "#fff9f6"
  },
  "cl-caption": {
    fontSize: 16,
    color: "#fff9f6"
  },
  "cl-note": {
    fontSize: 14,
    color: "#ddcabb"
  },
  "cl-on": {
    width: 52,
    height: 32,
    borderRadius: 18,
    padding: 3,
    flexDirection: "row",
    alignItems: "center",
    backgroundColor: "#cf854d",
    justifyContent: "flex-end"
  },
  "cl-off": {
    width: 52,
    height: 32,
    borderRadius: 18,
    padding: 3,
    flexDirection: "row",
    alignItems: "center",
    backgroundColor: "#564e4a",
    borderWidth: 2,
    borderColor: "#928780"
  },
  "cl-knob-on": {
    borderRadius: 14,
    width: 24,
    height: 24,
    backgroundColor: "#fff9f6"
  },
  "cl-knob": {
    borderRadius: 14,
    width: 17,
    height: 17,
    backgroundColor: "#a39b95"
  },
  "cl-tab": {
    flex: 1,
    minWidth: 0,
    height: 74,
    alignItems: "center",
    justifyContent: "center"
  },
  "cl-icon": {
    fontSize: 25,
    textAlign: "center",
    color: "#fff9f6"
  },
  "cl-icon-on": {
    fontSize: 25,
    textAlign: "center",
    color: "#cf854d"
  },
  "cl-tab-name": {
    fontSize: 12,
    textAlign: "center",
    color: "#fff9f6"
  },
  "cl-tab-on": {
    fontSize: 12,
    textAlign: "center",
    color: "#cf854d"
  },
  "cl-key": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 44,
    borderRadius: 24,
    paddingLeft: 10,
    paddingRight: 10
  },
  "cl-tool": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 44,
    borderRadius: 24,
    width: 46,
    height: 48
  },
  "cl-add": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 44,
    borderRadius: 17,
    backgroundColor: "#cf854d",
    width: 58,
    height: 58
  },
  "cl-play": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 44,
    borderRadius: 24,
    width: 46,
    height: 48
  },
  "cl-primary": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 48,
    borderRadius: 24,
    minWidth: 92,
    paddingLeft: 15,
    paddingRight: 15,
    backgroundColor: "#cf854d"
  },
  "cl-secondary": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 48,
    borderRadius: 24,
    minWidth: 92,
    paddingLeft: 15,
    paddingRight: 15,
    backgroundColor: "#432b1d"
  },
  "cl-stop": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 48,
    borderRadius: 24,
    minWidth: 92,
    paddingLeft: 15,
    paddingRight: 15,
    backgroundColor: "#b84246"
  },
  "cl-day": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 36,
    borderRadius: 24,
    height: 36,
    width: 34
  },
  "cl-day-on": {
    alignItems: "center",
    justifyContent: "center",
    minHeight: 36,
    borderRadius: 24,
    height: 36,
    width: 34,
    backgroundColor: "#cf854d"
  },
  "cl-selected": {
    alignItems: "flex-start",
    justifyContent: "center",
    minHeight: 44,
    borderRadius: 24
  },
  "cl-option": {
    alignItems: "flex-start",
    justifyContent: "center",
    minHeight: 44,
    borderRadius: 24
  },
  "cl-key-text": {
    fontSize: 16,
    color: "#cf854d"
  },
  "cl-tool-text": {
    color: "#fff9f6",
    fontSize: 25
  },
  "cl-play-text": {
    color: "#fff9f6",
    fontSize: 25
  },
  "cl-add-text": {
    color: "#fff9f6",
    fontSize: 30
  },
  "cl-primary-text": {
    fontSize: 17,
    color: "#fff9f6"
  },
  "cl-secondary-text": {
    fontSize: 17,
    color: "#fff9f6"
  },
  "cl-stop-text": {
    fontSize: 17,
    color: "#fff9f6"
  },
  "cl-laps": {
    maxHeight: 180,
    gap: 8
  },
  "cl-backdrop": {
    position: "absolute",
    top: 0,
    left: 0,
    bottom: 0,
    right: 0,
    backgroundColor: "rgba(0,0,0,0.48)",
    alignItems: "center",
    justifyContent: "center",
    padding: 18
  },
  "cl-sheet": {
    backgroundColor: "#2b2a30",
    borderRadius: 28,
    padding: 22,
    width: "100%",
    maxWidth: 380,
    gap: 15
  },
  "cl-title": {
    fontSize: 23,
    color: "#cf854d",
    marginBottom: 8
  },
  "cl-option-text": {
    color: "#fff9f6",
    fontSize: 17
  },
  "cl-selected-text": {
    color: "#cf854d",
    fontSize: 17
  },
  "cl-field": {
    flex: 1,
    minWidth: 0,
    gap: 5
  },
  "cl-number": {
    backgroundColor: "#403d45",
    borderRadius: 12,
    padding: 10,
    height: 50,
    color: "#fff9f6",
    fontSize: 23,
    width: "100%",
    textAlign: "center"
  },
  "cl-label": {
    backgroundColor: "#403d45",
    borderRadius: 12,
    padding: 10,
    height: 50,
    color: "#fff9f6",
    fontSize: 19,
    width: "100%"
  },
  "cl-repeat": {
    gap: 9
  },
  "cl-day-text": {
    color: "#fff9f6",
    fontSize: 15
  },
  "cl-day-on-text": {
    color: "#fff9f6",
    fontSize: 15
  },
  "cl-error": {
    fontSize: 14,
    color: "#ffb4a3",
    textAlign: "center"
  }
});

interface Props {
  id?: string;
  "aria-label"?: string;
  role?: string;
  type?: "button";
  size?: "small" | "medium";

  component?: "span";
  className?: string;
  children?: ReactNode;
  onClick?: () => void;
  disabled?: boolean;
  variant?: string;
  color?: string;
}

function classes(name = ""): TextStyle[] {
  return name.split(" ").map((key) => styles[key as keyof typeof styles]);
}

export function Box({ className, children, ...props }: Props) {
  if (className === "cl-scroll" || className === "cl-laps") {
    return <ScrollView style={classes(className)}>{children}</ScrollView>;
  }
  return (
    <View
      nativeID={props.id}
      accessibilityLabel={props["aria-label"]}
      style={classes(className)}
    >
      {children}
    </View>
  );
}

export function Typography({ className, children, variant, id, role }: Props) {
  return (
    <Text
      nativeID={id}
      accessibilityLiveRegion={role === "status" ? "polite" : "none"}
      numberOfLines={
        className?.includes("tm-name") || className?.startsWith("calc-") ? 1 : undefined
      }
      style={[
        { color: "#222", fontSize: 13 },
        variant === "h6" && { fontSize: 20, fontWeight: "500" },
        ...classes(className),
        ...classes(id)
      ]}
    >
      {children}
    </Text>
  );
}

export function ButtonBase({
  className = "",
  children,
  onClick,
  "aria-label": label
}: Props) {
  const heading = className.includes("tm-heading");
  return (
    <Pressable
      accessibilityRole="button"
      accessibilityLabel={label}
      onPress={onClick}
      style={({ pressed }) => [...classes(className), { opacity: pressed ? 0.7 : 1 }]}
    >
      {heading ? (
        <Text
          style={{
            fontSize: 12,
            fontWeight: "500",
            color: className.includes("tm-sorted") ? accent : secondary
          }}
        >
          {(children as ReactElement<Props>).props.children}
        </Text>
      ) : (
        children
      )}
    </Pressable>
  );
}

export function Button({
  className = "",
  disabled,
  variant,
  color,
  size,
  children,
  onClick,
  ...props
}: Props) {
  const key = className.includes("calc-key");
  const tint =
    color === "error" || className.includes("calc-clear")
      ? "#b71c1c"
      : color === "primary" || className === "cl-start"
        ? "#1976d2"
        : accent;
  const foreground =
    variant === "contained" || className.includes("calc-active")
      ? "white"
      : className.includes("calc-operation")
        ? "#0d47a1"
        : className.startsWith("calc-") && !className.includes("calc-clear")
          ? "#17212b"
          : tint;
  return (
    <Pressable
      accessibilityRole="button"
      accessibilityLabel={props["aria-label"]}
      disabled={disabled}
      onPress={onClick}
      style={({ pressed }) => [
        {
          alignItems: "center",
          justifyContent: "center",
          paddingHorizontal: 12,
          minHeight: 36,
          borderRadius: 20,
          borderWidth: variant === "outlined" ? 1 : 0,
          borderColor: tint,
          backgroundColor: variant === "contained" ? tint : "transparent",
          opacity: disabled ? 0.4 : pressed ? 0.7 : 1
        },
        ...classes(className)
      ]}
    >
      <Text
        numberOfLines={1}
        adjustsFontSizeToFit
        style={{
          fontSize: key ? (size === "small" ? 16 : 22) : 14,
          fontWeight: "500",
          color: foreground
        }}
      >
        {children}
      </Text>
    </Pressable>
  );
}

export function InputBase({
  "aria-label": label,
  className,
  type,
  inputProps,
  placeholder,
  value,
  onChange
}: {
  "aria-label"?: string;
  placeholder?: string;
  className?: string;
  type?: string;
  inputProps?: { min?: number; max?: number; maxLength?: number };
  value: string;
  onChange: (event: { target: { value: string } }) => void;
}) {
  return (
    <TextInput
      placeholder={placeholder}
      keyboardType={type === "number" ? "number-pad" : "default"}
      maxLength={inputProps?.maxLength}
      placeholderTextColor={className ? "#c4b7af" : undefined}
      accessibilityLabel={label ?? placeholder}
      value={value}
      onChangeText={(text) => onChange({ target: { value: text } })}
      style={
        className
          ? classes(className)
          : {
              ...grow,
              height: 40,
              paddingHorizontal: 12,
              borderWidth: 1,
              borderColor: "#939698",
              borderRadius: 10,
              fontSize: 16,
              color: "#222"
            }
      }
    />
  );
}

interface TabProps<T = number | string> {
  compact?: boolean;
  label: string;
  value: T;
  selected?: boolean;
  onClick?: () => void;
}

export function Tab({ label, selected, onClick, compact }: TabProps) {
  return (
    <Pressable
      accessibilityRole="tab"
      accessibilityState={{ selected }}
      onPress={onClick}
      style={{
        flex: 1,
        minHeight: compact ? 44 : 40,
        alignItems: "center",
        justifyContent: "center",
        backgroundColor: compact
          ? selected
            ? "#96cbc6"
            : "transparent"
          : selected
            ? "#e3f2fd"
            : "#f0f3f5",
        borderRadius: compact ? 16 : 20
      }}
    >
      <Text
        style={{
          fontSize: compact ? 13 : 14,
          color: compact
            ? selected
              ? "#222"
              : secondary
            : selected
              ? "#0d47a1"
              : "#53616f",
          fontWeight: "500"
        }}
      >
        {label}
      </Text>
    </Pressable>
  );
}

export function Tabs<T extends string | number>({
  value,
  onChange,
  className,
  children
}: {
  value: T;
  onChange: (event: unknown, value: T) => void;
  className: string;
  children: ReactElement<TabProps<T>>[];
}) {
  return (
    <View style={classes(className)}>
      {Children.map(children, (child) =>
        cloneElement(child, {
          compact: className === "tm-tabs",
          selected: child.props.value === value,
          onClick: () => onChange(null, child.props.value)
        })
      )}
    </View>
  );
}
