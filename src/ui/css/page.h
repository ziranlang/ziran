#ifndef ZIRAN_CSS_PAGE_H
#define ZIRAN_CSS_PAGE_H

/* The look of a page before its own style sheets, as in Chromium. Elements that are
 * missing here look the same in a page and in a window of components. */
#define CSS_PAGE                                                                       \
  "html{font-family:\"Times New Roman\",serif}"                                        \
  "body{margin:8px}"                                                                   \
  "h1,h2,h3,h4,h5,h6{font-weight:bold}"                                                \
  "h1{font-size:2em;margin:.67em 0}"                                                   \
  "h2{font-size:1.5em;margin:.83em 0}"                                                 \
  "h3{font-size:1.17em;margin:1em 0}"                                                  \
  "h4{font-size:1em;margin:1.33em 0}"                                                  \
  "h5{font-size:.83em;margin:1.67em 0}"                                                \
  "h6{font-size:.67em;margin:2.33em 0}"                                                \
  "dir,dl,menu,ol,p,pre,ul{margin:1em 0}"                                              \
  ":is(dir,menu,ol,ul) :is(dir,dl,menu,ol,ul){margin:0}"                               \
  "address,dt,li{margin:0}"                                                            \
  "dd{margin:0 0 0 40px}"                                                              \
  "blockquote,figure{margin:1em 40px}"                                                 \
  "hr{margin:.5em auto;border:1px solid;border-color:#9a9a9a #eee #eee #9a9a9a}"       \
  "address,cite,dfn,em,i,var{font-style:italic}"                                       \
  "ins,u{text-decoration:underline}"                                                   \
  "del,s,strike{text-decoration:line-through}"                                         \
  "abbr[title],acronym[title]{text-decoration:underline dotted}"                       \
  "a[href]{color:#0000ee;text-decoration:underline;cursor:pointer}"                    \
  "a[href]:active{color:red}"                                                          \
  "code,kbd,pre,samp,tt{font-family:monospace}"                                        \
  "pre{font-size:1em;white-space:pre}"                                                 \
  "small,sub,sup{font-size:smaller}"                                                   \
  "big{font-size:larger}"                                                              \
  "mark{background:yellow;color:black}"                                                \
  "q::before{content:\"\\201c\"}"                                                      \
  "q::after{content:\"\\201d\"}"                                                       \
  "center{text-align:center}"
#endif
