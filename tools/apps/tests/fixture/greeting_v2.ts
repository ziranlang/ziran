// The installed greeting application, revision 2: same contract, new text,
// so an upgrade changes the artifact identity and drops the cached child.
export function GreetingService(request: string): string {
  if (request === "api") {
    return '{"id":"greeting","api":1}';
  }
  return "Hello from greeting v2";
}
