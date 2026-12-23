// A program with a class opens an application with a class of the same number.
import { requestInstalledApp } from "ziran/app/installed";
import { tagged } from "./parents_own.c";

console.log(tagged("host"));
console.log(requestInstalledApp("parents-guest", 1, "guest"));
console.log(requestInstalledApp("parents-guest", 1, "later"), tagged("again"));
