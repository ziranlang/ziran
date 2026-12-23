// Where the elements of a page are: blocks, lines, floats, tables, positioned boxes, flex
// containers and grids, and what scrolls.
import { print } from "ziran";

const CASES = [
  "<div id=b style='margin:20px'><div id=c style='margin:30px;height:10px'></div></div><div id=d style='height:5px'></div>",
  "<div id=b style='height:10px;margin-bottom:20px'></div><div id=c style='margin-top:-5px;height:10px'></div>",
  "<div id=b style='overflow:hidden'><div id=c style='margin:15px;height:10px'></div></div>",
  "<div id=b style='border:1px solid;padding:3px;width:50%'><div id=c style='width:50%;padding:10%;height:5px'></div></div>",
  "<div id=b style='width:200px;height:100px;position:relative;border:5px solid'><div id=c style='position:absolute;right:0;bottom:0;width:20px;height:10px'></div><div id=d style='position:absolute;inset:10px'></div></div>",
  "<div id=b style='width:200px;height:100px;position:relative;padding:7px'><div id=c style='position:absolute;width:20px;height:10px;margin:3px'></div><div id=d style='position:relative;left:10px;top:-4px;height:8px'></div></div>",
  "<div id=b style='width:200px;height:100px;position:relative'><div id=c style='position:absolute;inset:0;margin:auto;width:50px;height:40px'></div><div id=d style='position:absolute;left:50%;top:50%;width:10px;height:10px;margin:-5px 0 0 -5px'></div></div>",
  "<div id=b style='display:flex;width:300px'><div id=c style='width:50px;height:20px'></div><div id=d style='flex:1;height:40px'></div><div id=e style='flex:2 1 30px'></div></div>",
  "<div id=b style='display:flex;width:300px;height:100px;align-items:center;justify-content:space-between'><div id=c style='width:50px;height:20px'></div><div id=d style='width:50px;height:40px'></div></div>",
  "<div id=b style='display:flex;width:300px;justify-content:center;gap:10px;padding:5px'><div id=c style='width:50px;height:20px;margin:2px'></div><div id=d style='width:50px;height:40px'></div></div>",
  "<div id=b style='display:flex;flex-direction:column;width:300px;height:200px;gap:4px'><div id=c style='height:20px'></div><div id=d style='flex:1'></div><div id=e style='height:30px;align-self:flex-end;width:40px'></div></div>",
  "<div id=b style='display:flex;width:100px'><div id=c style='width:100px;height:9px'></div><div id=d style='width:300px'></div></div>",
  "<div id=b style='display:flex;width:300px;flex-wrap:wrap'><div id=c style='width:200px;height:20px'></div><div id=d style='width:200px;height:20px'></div><div id=e style='flex:1;height:5px'></div></div>",
  "<div id=b style='display:flex;flex-direction:row-reverse;width:300px'><div id=c style='width:50px;height:20px'></div><div id=d style='width:60px;height:20px;margin-right:auto'></div></div>",
  "<div id=b><span id=c style='display:inline-block;width:30px;height:20px'></span><span id=d style='display:inline-block;width:30px;height:40px'></span></div>",
  "<div id=b style='width:100px'><span id=c style='display:inline-block;width:60px;height:20px'></span><span id=d style='display:inline-block;width:60px;height:40px'></span></div>",
  "<div id=b style='text-align:right;width:200px'><span id=c style='display:inline-block;width:60px;height:20px;vertical-align:top'></span></div>",
  "<div id=b style='text-align:center;width:200px'><img id=c width=60 height=20 style='vertical-align:top'></div>",
  "<div id=b style='width:200px;height:50px;overflow:auto'><div id=c style='height:300px;width:20px'></div></div>",
  "<div id=b style='box-sizing:border-box;width:100px;height:40px;padding:10px;border:5px solid'><div id=c style='height:100%'></div></div>",
  "<div id=b style='max-width:100px;min-height:30px'><div id=c style='width:150%;height:10px'></div></div>",
  "<div id=b style='margin:0 auto;width:100px;height:5px'></div><div id=c style='margin-left:auto;width:100px;height:5px'></div>",
  "<div id=b style='display:none'><div id=c></div></div><div id=d style='visibility:hidden;height:4px'></div>",
  "<table id=b style='border-collapse:collapse'><tr id=c><td id=d style='width:50px;height:20px;padding:0'></td><td id=e style='width:70px;padding:0'></td></tr></table>",
  "<div id=b style='float:left;width:50px;height:20px'></div><div id=c style='float:right;width:50px;height:20px'></div><div id=d style='clear:both;height:3px'></div>",
  "<div id=b style='display:grid;grid-template-columns:100px 1fr;width:300px;gap:10px'><div id=c style='height:20px'></div><div id=d></div><div id=e style='height:7px'></div></div>",
  "<div id=b style='display:grid;grid-template-columns:repeat(3,1fr);width:300px'><div id=c style='height:20px'></div><div id=d></div><div id=e></div></div>",
  "<div id=b style='width:33.33%;height:10.5px'><div id=c style='width:33.33%;height:3.3px'></div></div>",
  "<div id=b style='width:10em;height:2rem;padding:1ex;font-size:20px'></div>",
  "<div id=b style='width:calc(100% - 50px);height:calc(10px * 2);margin-left:calc(10px + 5%)'></div>",
  "<div id=b style='aspect-ratio:2/1;width:100px'></div>",
  "<div id=b style='width:100px;height:100px;border:3px solid;position:relative'><div id=c style='margin:10px;position:relative;height:20px;border:2px solid'><div id=d style='height:5px;margin:4px'></div></div></div>",
  "<div id=b style='display:inline-block;height:10px;width:10px'></div><div id=c style='display:inline-flex;height:10px'><i id=d style='width:12px'></i></div>",
  "<section id=b style='padding:10px'><h1 id=c style='margin:10px 0;height:20px'></h1><p id=d style='margin:5px 0;height:10px'></p></section>",
  "<div id=b style='transform:translate(10px,20px);width:10px;height:10px'></div>",
  "<div id=b style='height:30px'>x</div><div id=c style='position:absolute;height:5px;width:6px'></div><div id=d style='margin-top:3px;height:4px'></div>",
  "<div id=b style='width:300px'><div id=c style='float:left;width:50px;height:30px;margin:2px'></div><div id=d style='height:10px'></div><div id=e style='overflow:hidden;height:5px'></div></div>",
  "<div id=b style='width:300px;overflow:hidden'><div id=c style='float:left;width:200px;height:30px'></div><div id=d style='float:left;width:200px;height:10px'></div><div id=e style='float:right;width:50px;height:5px'></div></div>",
  "<div id=b style='width:300px'><div id=c style='float:left;width:50px;height:30px'></div><div id=d style='float:left;clear:left;width:40px;height:10px'></div><div id=e style='clear:left;height:5px'></div></div>",
  "<table id=b style='width:200px'><tr id=c><td id=d style='width:50px;height:20px'></td><td id=e></td></tr></table>",
  "<div id=b style='display:grid;grid-template-columns:50px 60px;grid-auto-rows:20px;width:300px;justify-content:center'><div id=c style='grid-column:2'></div><div id=d style='grid-column:1 / 3'></div><div id=e style='grid-row:3;grid-column:1'></div></div>",
  "<div id=b style='display:grid;grid-template-areas:\"a a\" \"b c\";width:200px;height:100px;gap:4px'><div id=c style='grid-area:a'></div><div id=d style='grid-area:b'></div><div id=e style='grid-area:c;align-self:center;height:10px'></div></div>",
  "<div id=b style='display:grid;place-items:center;width:200px;height:100px'><div id=c style='width:20px;height:10px'></div></div>",
  "<div id=b style='display:grid;grid-template-columns:repeat(auto-fill,minmax(80px,1fr));width:300px'><div id=c style='height:3px'></div><div id=d></div><div id=e></div></div>",
  "<div id=b style='display:flex;width:300px;height:60px'><div id=c style='width:50px;display:flex;flex-direction:column'><div id=d style='flex:1'></div><div id=e style='height:10px'></div></div></div>",
  "<div id=b style='display:flex;align-items:flex-start;width:300px'><div id=c style='width:50px;margin:auto;height:9px'></div><div id=d style='min-width:80px;flex:0 0 10px;height:12px'></div><div id=e style='flex:1;max-width:30px;height:4px'></div></div>",
  "<div id=b style='display:flex;flex-wrap:wrap;width:100px;height:100px;gap:5px'><div id=c style='width:60px;height:10px'></div><div id=d style='width:60px;height:10px'></div></div>",
  "<div id=b style='display:inline-flex;gap:3px'><div id=c style='width:20px;height:10px'></div><div id=d style='width:20px;height:10px;order:-1'></div></div>",
  "<div id=b style='width:100px;border:2px solid'><div id=c style='margin-left:-10px;margin-top:-3px;height:10px'></div></div>",
  "<div id=b style='min-width:50%;width:10px;height:1px'></div><div id=c style='max-width:50%;height:1px'></div>",
  "<div id=b style='position:relative;width:100px;height:50px'><span id=c style='position:absolute;bottom:0;right:0;width:10px;height:10px;border:1px solid'></span><div id=d style='position:absolute;width:50%;height:50%;left:25%'></div></div>",
  "<div id=b style='position:absolute;top:10px;left:10px;border:1px solid'><div id=c style='width:30px;height:10px'></div></div>",
  "<div id=b style='padding:5px'><div id=c style='position:absolute;height:5px;width:6px'></div></div>",
  "<fieldset id=b style='height:10px'></fieldset><hr id=c><blockquote id=d style='height:3px'></blockquote>",
  "<h1 id=b style='height:3px'></h1><h3 id=c style='height:3px'></h3><dl id=d><dd id=e style='height:3px'></dd></dl>",
  "<div id=b style='font-size:20px;height:1em;width:2em;margin-left:1rem'><div id=c style='font-size:50%;width:3em;height:1em'></div></div>",
  "<div id=b style='border-width:1px 2px 3px 4px;border-style:solid;width:40px;height:30px'></div>",
  "<div id=b style='width:100px;margin:10px'><img id=c width=30 height=20 style='display:block'><img id=d style='width:50%;height:10px;display:block'></div>"
];

const TESTS = [
  "[b.scrollTop, b.scrollLeft, b.scrollHeight, b.scrollWidth, b.clientHeight].join()",
  "b.scrollTop = 30; [b.scrollTop, i.getBoundingClientRect().top - b.getBoundingClientRect().top, i.offsetTop].join()",
  "b.scrollTop = 9999; b.scrollTop",
  "b.scrollTop = -5; b.scrollTop",
  "b.scrollTo(0, 20); b.scrollTop",
  "b.scrollTo({ top: 25 }); b.scrollBy(0, 5); b.scrollBy({ top: -10 }); b.scrollTop",
  "p.scrollTop = 5; p.scrollTop",
  "i.scrollIntoView(); b.scrollTop",
  "b.scrollTop = 0; i.scrollIntoView({ block: 'end' }); b.scrollTop",
  "b.scrollTop = 0; i.scrollIntoView({ block: 'center' }); b.scrollTop",
  "b.scrollTop = 0; i.scrollIntoView({ block: 'nearest' }); b.scrollTop",
  "b.scrollTop = 0; i.scrollIntoView(false); b.scrollTop",
  "i.checkVisibility() + '' + n.checkVisibility() + v.checkVisibility() + v.checkVisibility({ visibilityProperty: true }) + v.checkVisibility({ checkOpacity: true })",
  "n.getClientRects().length + ' ' + i.getClientRects().length + ' ' + i.getClientRects()[0].width + ' ' + i.getClientRects().item(0).width + i.getClientRects().item(3)",
  "JSON.stringify(n.getBoundingClientRect())",
  "n.offsetParent + '|' + n.offsetWidth + '|' + String(document.body.offsetParent) + '|' + i.offsetParent.id + '|' + f.offsetParent",
  "document.elementFromPoint(5, 5).id + '|' + document.elementsFromPoint(5, 5).map(e => e.id || e.tagName).join()",
  "document.elementFromPoint(-1, 5) + '|' + document.elementsFromPoint(-1, 5).length",
  "document.elementFromPoint(305, 3).id + '|' + document.elementFromPoint(700, 700).tagName",
  "document.elementFromPoint()",
  "b.getHTML().length === b.innerHTML.length",
  "p.outerText = 'a\\nb'; b.innerHTML.slice(0, 20)",
  "b.setPointerCapture(1)",
  "b.hasPointerCapture(1)",
  "b.prefix + '|' + b.currentCSSZoom",
  "[document.documentElement.clientWidth === innerWidth, document.documentElement.scrollTop, document.documentElement.scrollHeight >= innerHeight].join()",
  "b.style.transform = 'scale(2)'; const r = b.getBoundingClientRect(); b.style.transform = ''; [r.width, r.height, r.x, r.y].join()",
  "b.style.transform = 'rotate(90deg)'; const r = b.getBoundingClientRect(); b.style.transform = ''; [r.width, r.height, r.x, r.y].map(Math.round).join()",
  "'offsetWidth' in b && 'scrollTop' in b && 'getClientRects' in b",
  "[b.clientLeft, b.clientTop, f.clientLeft].join()"
];

const PAGE =
  "<div id=b style='width:200px;height:50px;overflow:hidden;position:relative;border:3px solid'><p id=p style='margin:0;height:100px'></p><div id=i style='height:20px;width:30px'></div><div style='height:200px'></div><div id=n style='display:none'></div><div id=v style='visibility:hidden;opacity:0'>x</div></div><div id=f style='position:fixed;left:300px;top:0;width:10px;height:10px;border:1px solid'></div>";

const SHOW =
  "window.show = (n) => { const e = document.getElementById(n); if (!e) return ''; const r = e.getBoundingClientRect(), o = e.offsetParent, c = getComputedStyle(e); return n + ': ' + [r.x, r.y, r.width, r.height].join() + ' | ' + [e.offsetLeft, e.offsetTop, e.offsetWidth, e.offsetHeight, o ? o.id || o.tagName : o].join() + ' | ' + [e.clientLeft, e.clientTop, e.clientWidth, e.clientHeight].join() + ' | ' + [e.scrollWidth, e.scrollHeight].join() + ' | ' + [c.width, c.height, c.marginLeft, c.left].join(' '); };";

function run(code: string) {
  const script = document.createElement("script");
  script.textContent = code;
  document.head.append(script);
}

export function main() {
  const page: any = window;
  document.head.innerHTML =
    "<style>html,body{margin:0;color:black;font:16px/16px serif}</style>";
  run(SHOW);
  document.body.style.width = "800px";
  for (const html of CASES) {
    document.body.innerHTML = html;
    print(html);
    run("window.got = ['b', 'c', 'd', 'e'].map(show).filter(Boolean).join('\\n  ')");
    print("  " + page.got);
  }
  document.body.style.width = "";
  for (const text of TESTS) {
    document.body.innerHTML = PAGE;
    const at = text.lastIndexOf("; ");
    const code =
      at < 0 || text.startsWith("[")
        ? "return " + text
        : text.slice(0, at) + "; return " + text.slice(at + 2);
    page.got = "nothing";
    run(
      "window.got = (function () { const [b, p, i, n, v, f] = ['b', 'p', 'i', 'n', 'v', 'f'].map(x => document.getElementById(x)); try { " +
        code +
        "; } catch (e) { return e.name + ': ' + e.message; } })();"
    );
    print(text + " => " + String(page.got));
  }
}
