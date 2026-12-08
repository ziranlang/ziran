import {byteLength} from "../text/utf8";

// Current Entity policy applies when creating a backup, never when opening one.
// The supported Unicode ranges match the original passphrase implementation.
export function validPasswordText(text:string):boolean {
  if(!text.length || byteLength(text)>511) return false;
  for(let i=0;i<text.length;i++) {
    const c=text.charCodeAt(i);
    if(c>=55296 && c<=56319) {if(++i>=text.length || text.charCodeAt(i)<56320 || text.charCodeAt(i)>57343) return false;}
    else if(c>=56320 && c<=57343) return false;
  }
  return true;
}
function lower(c:number):boolean {
  if(c>=97 && c<=122 || c>=223 && c<=255 && c!==247) return true;
  if(c>=256 && c<=311 || c>=330 && c<=375 || c>=1120 && c<=1153 || c>=1162 && c<=1215) return c%2===1;
  if(c>=313 && c<=328 || c>=377 && c<=382) return c%2===0;
  return c===312 || c===383 || c>=940 && c<=974 || c>=1072 && c<=1119 ||
    c>=1377 && c<=1415 || c>=65345 && c<=65370;
}
function number(c:number):boolean {
  return c>=48 && c<=57 || c>=1632 && c<=1641 || c>=1776 && c<=1785 ||
    c>=2406 && c<=2415 || c>=3664 && c<=3673 || c>=65296 && c<=65305;
}
export function newBackupPassword(text:string):boolean {
  if(!validPasswordText(text)) return false;
  let count=0,hasNumber=false,hasLower=false;
  for(let i=0;i<text.length;i++) {
    let c=text.charCodeAt(i);
    if(c>=55296 && c<=56319) c=65536+(c-55296)*1024+text.charCodeAt(++i)-56320;
    count++;if(number(c)) hasNumber=true;if(lower(c)) hasLower=true;
  }
  return count>=8 && hasNumber && hasLower;
}
