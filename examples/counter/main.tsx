import { signal } from "ziran";

export const ziran = {
  id: "counter",
  name: "Ziran Counter",
  version: "0.1.0",
  description: "A small reactive counter application.",
  author: "Ziran <hello@ziran-lang.org>",
  license: "MIT",
  homepage: "https://ziran-lang.org/apps/counter",
  categories: ["Utility"],
  keywords: ["counter", "example", "ziran"],
  lang: "en",
  dir: "ltr",
  themeColor: "#101010",
  colorScheme: "dark light",
  canonical: "https://ziran-lang.org/apps/counter/",
  icon: "icon.png",
  social: {
    og: {
      title: "Ziran Counter",
      description: "A small reactive counter application.",
      image: "social.png",
      siteName: "Ziran"
    },
    twitter: {
      card: "summary_large_image",
      site: "@ziranlang",
      creator: "@ziranlang"
    }
  }
};

export interface CounterProps {
  start?: number;
  onChange?: (n: number) => void;
}

export function Counter(props: CounterProps) {
  const n = signal(props.start ?? 0);
  const onChange = props.onChange;
  const inc = () => {
    const next = n.value + 1;
    n.value = next;
    if (onChange) {
      onChange(next);
    }
  };
  return (
    <div padding={16}>
      <p color="#fff" font-size={16}>
        count: {n.value}
      </p>
      <button onClick={inc}>+1</button>
    </div>
  );
}

export default (
  <window title="counter" w={220} h={140} bg="#101010">
    <Counter start={0} />
  </window>
);
