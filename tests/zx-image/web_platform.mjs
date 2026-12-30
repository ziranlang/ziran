const failure = async (action) => {
  try {
    return String(await action());
  } catch (error) {
    return error.name;
  }
};
// Files that belong to the page.
const root = await navigator.storage.getDirectory();
const folder = await root.getDirectoryHandle("probe", { create: true });
const file = await folder.getFileHandle("note.txt", { create: true });
const out = await file.createWritable();
await out.write("abcdef");
await out.write({ type: "write", position: 1, data: new Uint8Array([88]) });
await out.truncate(4);
print((await file.getFile()).size);
await out.close();
print(await (await file.getFile()).text(), (await file.getFile()).type);
print((await root.resolve(file)).join("/"), await file.isSameEntry(folder));
for await (const [name, handle] of folder) {
  print(name, handle.kind, handle instanceof FileSystemHandle);
}
print(await failure(() => root.removeEntry("probe")));
await root.removeEntry("probe", { recursive: true });
print(
  await failure(() => file.getFile()),
  await failure(() => root.getFileHandle("a/b"))
);

// Classes that check what they get.
const data = new MediaMetadata({
  title: "Song",
  artwork: [{ src: "https://a.test/b.png" }]
});
navigator.mediaSession.metadata = data;
print(
  navigator.mediaSession.metadata.title,
  Object.isFrozen(data.artwork),
  data.artwork[0].src
);
print(
  await failure(() =>
    navigator.mediaSession.setPositionState({ duration: 1, position: 2 })
  )
);
const item = new ClipboardItem({ "text/plain": "text" });
print(item.types.join(), await (await item.getType("text/plain")).text());
print(ClipboardItem.supports("image/png"), await failure(() => item.getType("a/b")));
const options = PublicKeyCredential.parseRequestOptionsFromJSON({
  challenge: "AAEC_w"
});
print(new Uint8Array(options.challenge).join(), options.userVerification);
print(
  await failure(() =>
    PublicKeyCredential.parseRequestOptionsFromJSON({ challenge: "!" })
  )
);
print(new PasswordCredential({ id: "me", password: "x" }).type);
const amount = { currency: "usd", value: "1.00" };
const methods = [{ supportedMethods: "basic-card" }];
const request = new PaymentRequest(methods, {
  id: "7",
  total: { label: "All", amount }
});
print(request.id, request.shippingOption, await failure(() => request.abort()));
for (const value of ["1.", "-1"]) {
  const total = { label: "All", amount: { currency: "USD", value } };
  print(await failure(() => new PaymentRequest(methods, { total })));
}
const words = new SpeechSynthesisUtterance("one");
words.rate = 20;
print(words.rate, words.text, speechSynthesis.speaking);
print(await failure(() => new PermissionStatus()));
print(Object.getPrototypeOf(PermissionStatus.prototype) === EventTarget.prototype);
print(
  navigator.getGamepads().every((pad) => pad === null),
  navigator.serviceWorker.controller
);

// Other windows know the same objects.
const frame = document.createElement("iframe");
document.body.append(frame);
const other = frame.contentWindow;
other.Geolocation.prototype.clearWatch.call(navigator.geolocation, 0);
print(
  other.Geolocation !== Geolocation,
  other.navigator.permissions !== navigator.permissions
);
other.eval("var one = 1; window.two = one + 1;");
print(other.two, other.eval("two + 1"));
