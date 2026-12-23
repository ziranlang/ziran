setTimeout(() => { throw new Error("sync timer"); }, 5); setTimeout(() => console.log("never"), 50);
