// The installed greeting application, revision 1. The identity probe answers
// the recorded contract; every other request answers the greeting text.
export function GreetingService(request: string): string {
  if (request === "api") {
    return '{"id":"greeting","api":1}';
  }
  return "Hello from greeting v1";
}
