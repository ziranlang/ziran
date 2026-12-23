window.addEventListener("unhandledrejection", (e) => { console.log("event", e.reason.message); if (e.reason.message === "quiet") e.preventDefault(); });
Promise.reject(new Error("quiet")); setTimeout(() => { console.log("next"); Promise.reject(new Error("loud")); setTimeout(() => console.log("never"), 20); }, 10);
