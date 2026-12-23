setTimeout(async () => { await null; throw new Error("in timer"); }, 5); setTimeout(() => console.log("never"), 50);
