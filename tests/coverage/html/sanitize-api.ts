import { verify } from "./api.ts";

const target = `const el=document.createElement('div');`;

function filter(ids: string[], body: string) {
  verify(ids, target + body);
}

filter(
  [
    "interface/Sanitizer",
    "constructor/Sanitizer.new Sanitizer(configuration)",
    "dictionary/SanitizerConfig",
    "dict-member/SanitizerConfig.elements",
    "Sanitizer.get()",
    "Element.setHTML(html, options)",
    "dictionary/SetHTMLOptions",
    "dict-member/SetHTMLOptions.sanitizer"
  ],
  `const s=new Sanitizer({elements:['b']});const copy=s.get();copy.elements.length=0;el.setHTML('<i>a</i><b>b</b>',{sanitizer:s});print(el.innerHTML==='<b>b</b>' && s.get().elements[0].name==='b');`
);
filter(
  [
    "Element.setHTMLUnsafe(html, options)",
    "dictionary/SetHTMLUnsafeOptions",
    "dict-member/SetHTMLUnsafeOptions.sanitizer",
    "dict-member/SanitizerConfig.removeElements",
    "dict-member/SanitizerConfig.removeAttributes",
    "dict-member/SanitizerConfig.replaceWithChildrenElements"
  ],
  `el.setHTMLUnsafe('<b id="a">x</b><i>y</i><u>z</u>',{sanitizer:{removeElements:['i'],removeAttributes:['id'],replaceWithChildrenElements:['u']}});print(el.innerHTML==='<b>x</b>z');`
);
filter(
  [
    "dict-member/SanitizerConfig.comments",
    "dict-member/SanitizerConfig.dataAttributes",
    "dict-member/SanitizerConfig.attributes",
    "Sanitizer.setComments(allow)",
    "Sanitizer.setDataAttributes(allow)"
  ],
  `const s=new Sanitizer({attributes:['id'],comments:true,dataAttributes:true});const html='<!--a--><i id="x" data-test="y" title="z"></i>';el.setHTMLUnsafe(html,{sanitizer:s});const allowed=el.innerHTML==='<!--a--><i id="x" data-test="y"></i>';s.setComments(false);s.setDataAttributes(false);el.setHTMLUnsafe(html,{sanitizer:s});print(allowed && el.innerHTML==='<i id="x"></i>');`
);
filter(
  [
    "dictionary/SanitizerElementNamespace",
    "dict-member/SanitizerElementNamespace.name",
    "dict-member/SanitizerElementNamespace._namespace",
    "typedef/SanitizerElement",
    "Sanitizer.removeElement(element)",
    "Sanitizer.allowElement(element)",
    "Sanitizer.replaceElementWithChildren(element)"
  ],
  `const s=new Sanitizer({});const html='<a>x</a><svg><a>y</a></svg><b>z</b>';const link={name:'a',namespace:'http://www.w3.org/2000/svg'};s.removeElement(link);s.replaceElementWithChildren('b');el.setHTMLUnsafe(html,{sanitizer:s});const svg=el.innerHTML==='<a>x</a><svg></svg>z';s.allowElement(link);el.setHTMLUnsafe(html,{sanitizer:s});print(svg && el.innerHTML==='<a>x</a><svg><a>y</a></svg>z');`
);
filter(
  [
    "dictionary/SanitizerAttributeNamespace",
    "dict-member/SanitizerAttributeNamespace.name",
    "dict-member/SanitizerAttributeNamespace._namespace",
    "typedef/SanitizerAttribute",
    "Sanitizer.removeAttribute(attribute)",
    "Sanitizer.allowAttribute(attribute)"
  ],
  `const s=new Sanitizer({});const attr={name:'href',namespace:'http://www.w3.org/1999/xlink'};const html='<svg><a href="a" xlink:href="b"></a></svg>';s.removeAttribute(attr);el.setHTMLUnsafe(html,{sanitizer:s});const kept=el.innerHTML==='<svg><a href="a"></a></svg>';s.allowAttribute(attr);el.setHTMLUnsafe(html,{sanitizer:s});print(kept && el.innerHTML===html);`
);
filter(
  [
    "dictionary/SanitizerElementNamespaceWithAttributes",
    "dict-member/SanitizerElementNamespaceWithAttributes.attributes",
    "dict-member/SanitizerElementNamespaceWithAttributes.removeAttributes",
    "typedef/SanitizerElementWithAttributes"
  ],
  `const s=new Sanitizer({elements:[{name:'b',attributes:['title']},{name:'i',removeAttributes:['id']}],attributes:['id']});el.setHTMLUnsafe('<b title="a" id="b"></b><i id="c"></i>',{sanitizer:s});print(el.innerHTML==='<b title="a" id="b"></b><i></i>');`
);
filter(
  ["Sanitizer.removeUnsafe()"],
  `const s=new Sanitizer({});s.removeUnsafe();el.setHTMLUnsafe('<script>1</script><b onclick="x">ok</b>',{sanitizer:s});print(el.innerHTML==='<b>ok</b>');`
);
filter(
  [
    "ShadowRoot.setHTML(html, options)",
    "ShadowRoot.setHTMLUnsafe(html, options)",
    "enum/SanitizerPresets",
    "enum-value/SanitizerPresets.default"
  ],
  `const root=el.attachShadow({mode:'open'});const html='<script>1</script><p>ok</p>';root.setHTMLUnsafe(html);const raw=root.innerHTML===html;root.setHTML(html,{sanitizer:'default'});print(raw && root.innerHTML==='<p>ok</p>');`
);
verify(
  [
    "Document.parseHTMLUnsafe(html, options)",
    "dictionary/ParseHTMLUnsafeOptions",
    "dict-member/ParseHTMLUnsafeOptions.sanitizer"
  ],
  `const doc=window.Document.parseHTMLUnsafe('<p onclick="x">ok</p><i>bad</i>',{sanitizer:{removeElements:['i']}});print(doc.body.innerHTML==='<p onclick="x">ok</p>');`
);
verify(
  ["Document.parseHTML(html, options)"],
  `const doc=window.Document.parseHTML('<p onclick="x">ok</p><script>bad</script>');print(doc.body.innerHTML==='<p>ok</p>');`
);
