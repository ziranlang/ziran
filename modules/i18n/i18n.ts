// Catalogs belong to the importing application. Rows use key|Text; the
// remainder of a row is preserved, including spaces and additional pipes.
export function createI18n(
  catalogs: string[]
): (language: number, key: string) => string {
  return (language: number, key: string): string => {
    if (
      language < 0 ||
      language >= catalogs.length ||
      Math.floor(language) !== language
    ) {
      return key;
    }
    const catalog = catalogs[language];
    let start = 0;
    while (start < catalog.length) {
      let end = catalog.indexOf("\n", start);
      if (end < 0) {
        end = catalog.length;
      }
      let contentEnd = end;
      if (contentEnd > start && catalog.charCodeAt(contentEnd - 1) === 13) {
        contentEnd--;
      }
      const separator = catalog.indexOf("|", start);
      if (
        separator > start &&
        separator < contentEnd &&
        catalog.slice(start, separator) === key
      ) {
        return catalog.slice(separator + 1, contentEnd);
      }
      start = end + 1;
    }
    return key;
  };
}
