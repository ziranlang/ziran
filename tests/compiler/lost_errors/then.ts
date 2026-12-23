Promise.resolve(1).then(() => { throw new Error("in then"); }).then(() => console.log("no"));
