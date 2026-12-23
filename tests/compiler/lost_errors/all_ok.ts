const bad = async (n: number) => { await null; throw new Error("bad " + n); };
Promise.all([bad(1), bad(2)]).catch((e) => console.log(e.message)); Promise.allSettled([bad(3), bad(4)]).then((r) => console.log(r.length)); Promise.race([bad(5), bad(6)]).catch((e) => console.log(e.message));
