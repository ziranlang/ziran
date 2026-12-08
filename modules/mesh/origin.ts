// The original Entity node contract: an origin, without user information,
// paths or request parameters. Plain HTTP is allowed only for loopback.
export function nodeOrigin(text:string):string {
  const value=text.charAt(text.length-1)==="/" ? text.slice(0,-1) : text;
  const secure=value.slice(0,8)==="https://";
  const start=secure ? 8 : value.slice(0,7)==="http://" ? 7 : -1;
  if (start<0 || value.length<=start) return "";
  let end=start;
  if (value.charAt(start)==="[") {
    end++;
    while (end<value.length && value.charAt(end)!=="]") {
      const c=value.charAt(end);
      if (!(c>="0" && c<="9" || c>="a" && c<="f" || c>="A" && c<="F" || c===":")) return "";
      end++;
    }
    if (end>=value.length || end<=start+2) return "";
    end++;
  } else while (end<value.length && value.charAt(end)!==":") {
    const c=value.charAt(end);
    if (!(c>="0" && c<="9" || c>="a" && c<="z" || c>="A" && c<="Z" || c==="-" || c===".")) return "";
    end++;
  }
  if (end===start || value.charAt(start)==="." || value.charAt(start)==="-" || value.charAt(end-1)==="." || value.charAt(end-1)==="-") return "";
  const host=value.slice(start,end);
  if (!secure && host!=="localhost" && host!=="127.0.0.1" && host!=="[::1]") return "";
  if (end<value.length) {
    if (value.charAt(end)!==":" || end+1===value.length) return "";
    let port=0;
    for (let i=end+1;i<value.length;i++) {
      const digit=value.charCodeAt(i)-48;
      if (digit<0 || digit>9 || port>65535) return "";
      port=port*10+digit;
    }
    if (port<1 || port>65535) return "";
  }
  return value;
}
