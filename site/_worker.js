export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.hostname === "ziran.kryonlabs.com") {
      url.protocol = "https:";
      url.hostname = "ziran-lang.org";
      return Response.redirect(url.toString(), 301);
    }
    // Read only the gallery catalog and WebP assets from its public master branch.
    if (/^\/showcase\/(apps\.json|images\/[a-z0-9-]+\.webp)$/.test(url.pathname)) {
      const file = url.pathname.slice("/showcase/".length);
      const catalog = file === "apps.json";
      const origin = "https://git.waozi.xyz/ziran/showcase/raw/branch/master/";
      const asset = await fetch(origin + file, {
        cf: { cacheEverything: true, cacheTtl: 120 }
      });
      if (!asset.ok) {
        return new Response(null, { status: asset.status });
      }
      return new Response(request.method === "HEAD" ? null : asset.body, {
        headers: {
          "Content-Type": catalog ? "application/json; charset=utf-8" : "image/webp",
          "X-Content-Type-Options": "nosniff",
          "Cache-Control": "public, max-age=120"
        }
      });
    }
    // Retired pages must not resolve to the site home page.
    if (
      (url.pathname.startsWith("/modules/") && url.pathname !== "/modules/") ||
      /^\/coverage\/workbook(?:\.html|\/)?$/.test(url.pathname) ||
      url.pathname === "/std" ||
      url.pathname === "/std.html" ||
      url.pathname.startsWith("/std/")
    ) {
      return new Response("This page has been removed.\n", {
        status: 410,
        headers: {
          "Content-Type": "text/plain; charset=utf-8",
          "Cache-Control": "no-cache"
        }
      });
    }
    const redirects = {
      "/docs/bundle": "/docs/zx04",
      "/docs/bundle.html": "/docs/zx04",
      "/docs/bundle/": "/docs/zx04",
      "/api": "/docs",
      "/api.html": "/docs",
      "/language": "/docs",
      "/language.html": "/docs",
      "/targets": "/docs/packaging.html",
      "/targets.html": "/docs/packaging.html",
      "/status": "/docs",
      "/status.html": "/docs",
      "/cockpit": "/coverage",
      "/cockpit.html": "/coverage",
      "/cockpit/": "/coverage",
      "/modules.html": "/modules",
      "/modules/": "/modules",
      "/coverage-modules": "/modules",
      "/coverage-modules.html": "/modules",
      "/coverage-modules/": "/modules",
      "/cockpit-modules": "/modules",
      "/cockpit-modules.html": "/modules",
      "/cockpit-modules/": "/modules"
    };
    const redirect = redirects[url.pathname];
    if (redirect) {
      url.pathname = redirect;
      return Response.redirect(url.toString(), 301);
    }
    if (url.pathname.startsWith("/guide/") || url.pathname.startsWith("/packages/")) {
      return Response.redirect(url.origin + "/docs", 301);
    }

    const response = await env.ASSETS.fetch(request);
    const headers = new Headers(response.headers);
    // Each preview uses the same content-versioned interpreter and image.
    if (
      response.ok &&
      (url.pathname.startsWith("/assets/mui-runtime/") ||
        url.pathname.startsWith("/assets/cui-runtime/") ||
        url.pathname.startsWith("/assets/framework-runtime/")) &&
      url.searchParams.has("v")
    ) {
      headers.set("Cache-Control", "public, max-age=31536000, immutable");
    }
    headers.set("X-Content-Type-Options", "nosniff");
    headers.set("Referrer-Policy", "strict-origin-when-cross-origin");
    headers.set("Permissions-Policy", "camera=(), microphone=(), geolocation=()");
    return new Response(response.body, {
      status: response.status,
      statusText: response.statusText,
      headers
    });
  }
};
