import { createLinkService } from "../../../modules/app/links";
import type { LinkProvider } from "../../../modules/app/links";

const provider: LinkProvider = {
  id: "sdk-links-notes",
  source: 0,
  read: () => ({
    status: "ok",
    data: {
      revision: "installed-r1",
      targets: [
        {
          source: 0,
          id: "notes",
          activity: 1,
          mask: 0,
          name: "café 😀",
          name_key: "",
          icon: 0,
          view: "open"
        }
      ],
      days: []
    }
  })
};
const boundService = createLinkService("sdk-links-notes", () => ({
  scope: { owner: "owner", node: "node" },
  provider
}));

export function SdkLinksNotesService(request: string): string {
  return boundService(request);
}
