// Endpoints used by the platform parity programs. The runner replaces this
// file's contents through the compiler overlay input so every backend
// receives the same port at build time; these defaults cover manual runs of
// the harness server with its default port.
export const httpBase = "http://127.0.0.1:47911";
export const websocketUrl = "ws://127.0.0.1:47911/ws";
export const refusedUrl = "ws://127.0.0.1:1/ws";
