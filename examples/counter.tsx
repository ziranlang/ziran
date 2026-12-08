import { useState, ZiranMetadata } from "ziran";

export const ziran: ZiranMetadata = {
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

export function Counter({ start = 0, onChange }: CounterProps) {
  const [n, setN] = useState(start);
  const inc = () => {
    const next = n + 1;
    setN(next);
    onChange?.(next);
  };
  return (
    <div padding={16}>
      <p color="#fff" font-size={16}>
        count: {n}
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
