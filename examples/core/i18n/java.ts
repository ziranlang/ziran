import { createI18n } from "../../../modules/i18n/i18n.ts";

export const I18n = {
  translate(catalogs: string[], index: number, key: string): string {
    return createI18n(catalogs)(index, key);
  }
};
