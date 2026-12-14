// Android reference adapter for the MUI props used by Calculator.
import { Children, cloneElement, type ReactElement, type ReactNode } from "react";
import { View, Pressable, Text, StyleSheet } from "react-native";

const styles = StyleSheet.create({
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
  "calc-wide": { flex: 2.15 }
});

interface Props {
  id?: string;
  type?: "button";
  className?: string;
  children?: ReactNode;
  "aria-label"?: string;
}

function classes(name = "") {
  return name.split(" ").map((token) => styles[token as keyof typeof styles]);
}

export function Box({ className, children }: Props) {
  return <View style={classes(className)}>{children}</View>;
}

export function Typography({ className, children, role }: Props & { role?: string }) {
  return (
    <Text
      numberOfLines={1}
      accessibilityLiveRegion={role === "status" ? "polite" : "none"}
      style={
        className === "calc-expression"
          ? { textAlign: "right", fontSize: 40, lineHeight: 50, color: "#17212b" }
          : { flex: 1, textAlign: "right", color: "#b02d3b" }
      }
    >
      {children}
    </Text>
  );
}

export function Button(
  props: Props & { onClick: () => void; size?: "small" | "medium" }
) {
  const name = props.className ?? "";
  const color = name.includes("calc-active")
    ? "white"
    : name.includes("calc-clear")
      ? "#b71c1c"
      : name.includes("calc-operation")
        ? "#0d47a1"
        : "#17212b";
  return (
    <Pressable
      accessibilityRole="button"
      accessibilityLabel={props["aria-label"]}
      onPress={props.onClick}
      style={({ pressed }) => [
        { alignItems: "center", justifyContent: "center", opacity: pressed ? 0.7 : 1 },
        ...(name
          ? classes(name)
          : [
              { width: 64, minHeight: 28, borderRadius: 16, backgroundColor: "#f0f3f5" }
            ])
      ]}
    >
      <Text
        style={{
          color,
          fontSize: props.size === "small" ? 16 : name ? 22 : 13,
          fontWeight: "500"
        }}
        numberOfLines={1}
        adjustsFontSizeToFit
      >
        {props.children}
      </Text>
    </Pressable>
  );
}

interface TabProps {
  label: string;
  value: number;
  selected?: boolean;
  onClick?: () => void;
}

export function Tab({ label, selected, onClick }: TabProps) {
  return (
    <Pressable
      accessibilityRole="tab"
      accessibilityState={{ selected }}
      onPress={onClick}
      style={{
        flex: 1,
        minHeight: 40,
        alignItems: "center",
        justifyContent: "center",
        backgroundColor: selected ? "#e3f2fd" : "#f0f3f5",
        borderRadius: 20
      }}
    >
      <Text style={{ color: selected ? "#0d47a1" : "#53616f", fontWeight: "500" }}>
        {label}
      </Text>
    </Pressable>
  );
}

export function Tabs({
  value,
  onChange,
  className,
  children
}: {
  value: number;
  onChange: (event: unknown, value: number) => void;
  className: string;
  children: ReactElement<TabProps>[];
}) {
  return (
    <View style={classes(className)}>
      {Children.map(children, (child) =>
        cloneElement(child, {
          selected: child.props.value === value,
          onClick: () => onChange(null, child.props.value)
        })
      )}
    </View>
  );
}
