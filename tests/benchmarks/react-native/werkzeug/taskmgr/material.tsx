import { Children, cloneElement, type ReactNode, type ReactElement } from "react";
import {
  View,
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
  "tm-status": { padding: 12, color: secondary }
});

interface Props {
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

export function Box({ className, children }: Props) {
  return <View style={classes(className)}>{children}</View>;
}

export function Typography({ className, children, variant }: Props) {
  return (
    <Text
      numberOfLines={className?.includes("tm-name") ? 1 : undefined}
      style={[
        { color: "#222", fontSize: 13 },
        variant === "h6" && { fontSize: 20, fontWeight: "500" },
        ...classes(className)
      ]}
    >
      {children}
    </Text>
  );
}

export function ButtonBase({ className = "", children, onClick }: Props) {
  const heading = className.includes("tm-heading");
  return (
    <Pressable
      accessibilityRole="button"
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

export function Button({ onClick, children, disabled, variant, color }: Props) {
  return (
    <Pressable
      accessibilityRole="button"
      disabled={disabled}
      onPress={onClick}
      style={({ pressed }) => ({
        paddingHorizontal: 12,
        minHeight: 36,
        justifyContent: "center",
        opacity: disabled ? 0.4 : pressed ? 0.65 : 1,
        borderRadius: 20,
        borderWidth: variant === "outlined" ? 1 : 0,
        borderColor: accent
      })}
    >
      <Text
        style={{
          color: color === "error" ? "#b71c1c" : accent,
          fontSize: 14,
          fontWeight: "500"
        }}
      >
        {children}
      </Text>
    </Pressable>
  );
}

export function InputBase({
  placeholder,
  value,
  onChange
}: {
  placeholder: string;
  value: string;
  onChange: (event: { target: { value: string } }) => void;
}) {
  return (
    <TextInput
      placeholder={placeholder}
      accessibilityLabel={placeholder}
      value={value}
      onChangeText={(text) => onChange({ target: { value: text } })}
      style={{
        ...grow,
        height: 40,
        paddingHorizontal: 12,
        borderWidth: 1,
        borderColor: "#939698",
        borderRadius: 10,
        fontSize: 16,
        color: "#222"
      }}
    />
  );
}

interface TabProps {
  label: string;
  value: string;
  selected?: boolean;
  onClick?: () => void;
}

export function Tab({ label, onClick, selected }: TabProps) {
  return (
    <Pressable
      accessibilityRole="tab"
      accessibilityState={{ selected }}
      onPress={onClick}
      style={{
        flex: 1,
        minHeight: 44,
        alignItems: "center",
        justifyContent: "center",
        backgroundColor: selected ? "#96cbc6" : "transparent",
        borderRadius: 16
      }}
    >
      <Text
        style={{
          fontSize: 13,
          fontWeight: "500",
          color: selected ? "#222" : secondary
        }}
      >
        {label}
      </Text>
    </Pressable>
  );
}

export function Tabs({
  children,
  value,
  onChange
}: {
  className?: string;
  children: ReactElement<TabProps>[];
  value: string;
  onChange: (e: unknown, v: string) => void;
}) {
  return (
    <View style={styles["tm-tabs"]}>
      {Children.map(children, (child) =>
        cloneElement(child, {
          selected: value === child.props.value,
          onClick: () => onChange(null, child.props.value)
        })
      )}
    </View>
  );
}
