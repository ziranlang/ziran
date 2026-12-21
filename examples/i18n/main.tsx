import { signal } from "ziran";
import { createI18n } from "../../modules/i18n/i18n";

const t = createI18n([
  "greeting|Hello\nnext|Change language\n",
  "greeting|Hallo\nnext|Sprache wechseln\n",
  "greeting|Hola\nnext|Cambiar idioma\n"
]);

const language = signal(0);

function TranslationExample() {
  return (
    <div padding={20} gap={12}>
      <p>{t(language.value, "greeting")}</p>
      <button
        onClick={() => {
          language.value = (language.value + 1) % 3;
        }}
      >
        {t(language.value, "next")}
      </button>
    </div>
  );
}

export default (
  <window title="Translation example" w={320} h={160}>
    <TranslationExample />
  </window>
);
