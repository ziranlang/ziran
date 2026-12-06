// Shared UI strings for Ziran apps. Import as `ziran/i18n`.
// t(locale, id): locale 0 = English, 1 = German. Add more locales per id.

export function t(locale: number, id: number): string {
  if (id == 0) {
    if (locale == 0) return "Guide";
    return "Anleitung";
  }
  if (id == 1) {
    if (locale == 0) return "Step ";
    return "Schritt ";
  }
  if (id == 2) {
    if (locale == 0) return " of 7";
    return " von 7";
  }
  if (id == 3) {
    if (locale == 0) return "The overview counts today completed habits.";
    return "Die Übersicht zählt die heutigen Habits.";
  }
  if (id == 4) {
    if (locale == 0) return "Completed habits earn coins. Spend them in the shop.";
    return "Erledigte Habits bringen Münzen. Im Shop ausgeben.";
  }
  if (id == 5) {
    if (locale == 0) return "Tap a circle to log a day, a habit for details. Drag to reorder or deactivate.";
    return "Kreis antippen zum Eintragen, Habit für Details. Ziehen sortiert oder deaktiviert.";
  }
  if (id == 6) {
    if (locale == 0) return "History shows weeks and a calendar; fill in past days.";
    return "Der Verlauf zeigt Wochen und Kalender; hole vergangene Tage nach.";
  }
  if (id == 7) {
    if (locale == 0) return "Statistics: streaks, last 30 days, totals.";
    return "Statistiken: Serien, letzte 30 Tage, Summen.";
  }
  if (id == 8) {
    if (locale == 0) return "Edit name, icon, color, schedule; track counts, spans or questions.";
    return "Name, Symbol, Farbe und Zeitplan ändern; Zählungen, Zeitspannen oder Fragen.";
  }
  if (id == 9) {
    if (locale == 0) return "Open a recorded day to see its entries.";
    return "Öffne einen Tag, um seine Einträge zu sehen.";
  }
  if (id == 10) {
    if (locale == 0) return "Guide complete";
    return "Anleitung abgeschlossen";
  }
  if (id == 11) {
    if (locale == 0) return "Restart guide";
    return "Anleitung neu starten";
  }
  if (id == 12) {
    if (locale == 0) return "Back";
    return "Zurück";
  }
  if (id == 13) {
    if (locale == 0) return "Next";
    return "Weiter";
  }
  if (id == 14) {
    if (locale == 0) return "Finish";
    return "Fertig";
  }
  return "Fertig";
}
