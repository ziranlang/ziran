import { t } from "../habits/locale";
import { DiaryDayDialog } from "./view";

export function DiaryEditor(props: { locale: () => number }) {
  return (
    <DiaryDayDialog
      label={() => t(props.locale(), "habit_link_diary")}
      save={() => t(props.locale(), "save_button")}
      cancel={() => t(props.locale(), "cancel_button")}
      preview={() => t(props.locale(), "diary_preview")}
      gallery={() => t(props.locale(), "diary_gallery")}
      insertPhoto={() => t(props.locale(), "diary_gallery_insert")}
      emptyGallery={() => t(props.locale(), "diary_gallery_empty")}
      keepEditing={() => t(props.locale(), "keep_editing")}
      back={() => t(props.locale(), "back_button")}
      next={() => t(props.locale(), "next_button")}
      error={() => t(props.locale(), "results_write_failed")}
      unavailable={() => t(props.locale(), "links_unavailable")}
    />
  );
}
