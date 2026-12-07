// Lone UTF-16 surrogates encode as the three-byte replacement character.
export function byteLength(text:string): number {
  let bytes=0;
  for (let i=0;i<text.length;i++) {
    const unit=text.charCodeAt(i);
    if (unit<128) bytes++;
    else if (unit<2048) bytes+=2;
    else if (unit>=55296 && unit<=56319 && i+1<text.length && text.charCodeAt(i+1)>=56320 && text.charCodeAt(i+1)<=57343) {bytes+=4;i++;}
    else bytes+=3;
  }
  return bytes;
}
