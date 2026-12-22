import { print, service } from "ziran";

const folders = service("image-folders");
let choosing = false;

function send(request: Record<string, unknown>): Record<string, unknown> {
  return JSON.parse(folders(JSON.stringify(request)) ?? '{"state":"none"}') as Record<
    string,
    unknown
  >;
}

/** Print every settled choice, and open a chosen folder. */
function poll(): boolean {
  if (!choosing) {
    return false;
  }
  const choice = send({ op: "choice" });
  if (choice.state === "pending") {
    return false;
  }
  choosing = false;
  print("choice=" + JSON.stringify(choice));
  if (choice.state === "ready") {
    print("list=" + JSON.stringify(send({ op: "restore", location: choice.location })));
  }
  return false;
}

function choose(): void {
  const started = send({ op: "choose" });
  print("choose=" + JSON.stringify(started));
  choosing = started.state === "pending";
}

export default (
  <window title="Folder check" w={400} h={300}>
    <main onFrame={poll}>
      <button style="width:200px;height:100px" onClick={choose}>
        Choose
      </button>
    </main>
  </window>
);
