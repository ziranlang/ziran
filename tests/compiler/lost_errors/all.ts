const bad = async (n: number) => { await null; throw new Error("bad " + n); };
Promise.all([bad(1), bad(2)]);
