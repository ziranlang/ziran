#ifndef ELEMENTS_H
#define ELEMENTS_H

enum {
  ELEM_NONE,
  ELEM_BLOCK,
  ELEM_INLINE,
  ELEM_BUTTON,
  ELEM_HR,
  ELEM_IMG,
  ELEM_INPUT,
  ELEM_ROW,
  ELEM_CELL,
  ELEM_SVG,
  ELEM_SHAPE,
  ELEM_SCENE3D,
  ELEM_OBJECT3D,
};

/*
 * name, kind, margin, padding, font size (0 = inherit)
 * Inline elements are flattened into their block's text by the view builder.
 */
#define ELEMENTS(X)                                                                    \
  X(a, ELEM_INLINE, 0, 0, 0)                                                           \
  X(abbr, ELEM_INLINE, 0, 0, 0)                                                        \
  X(acronym, ELEM_INLINE, 0, 0, 0)                                                     \
  X(address, ELEM_BLOCK, 8, 0, 0)                                                      \
  X(area, ELEM_NONE, 0, 0, 0)                                                          \
  X(article, ELEM_BLOCK, 0, 0, 0)                                                      \
  X(aside, ELEM_BLOCK, 0, 0, 0)                                                        \
  X(audio, ELEM_IMG, 0, 0, 0)                                                          \
  X(b, ELEM_INLINE, 0, 0, 0)                                                           \
  X(base, ELEM_NONE, 0, 0, 0)                                                          \
  X(bdi, ELEM_INLINE, 0, 0, 0)                                                         \
  X(bdo, ELEM_INLINE, 0, 0, 0)                                                         \
  X(big, ELEM_INLINE, 0, 0, 0)                                                         \
  X(blockquote, ELEM_BLOCK, 8, 0, 0)                                                   \
  X(body, ELEM_BLOCK, 0, 0, 0)                                                         \
  X(br, ELEM_INLINE, 0, 0, 0)                                                          \
  X(button, ELEM_BUTTON, 0, 6, 13)                                                     \
  X(canvas, ELEM_IMG, 0, 0, 0)                                                         \
  X(caption, ELEM_BLOCK, 0, 0, 0)                                                      \
  X(center, ELEM_BLOCK, 0, 0, 0)                                                       \
  X(cite, ELEM_INLINE, 0, 0, 0)                                                        \
  X(code, ELEM_INLINE, 0, 0, 0)                                                        \
  X(col, ELEM_NONE, 0, 0, 0)                                                           \
  X(colgroup, ELEM_NONE, 0, 0, 0)                                                      \
  X(data, ELEM_INLINE, 0, 0, 0)                                                        \
  X(datalist, ELEM_NONE, 0, 0, 0)                                                      \
  X(dd, ELEM_BLOCK, 4, 0, 0)                                                           \
  X(del, ELEM_INLINE, 0, 0, 0)                                                         \
  X(details, ELEM_BLOCK, 0, 0, 0)                                                      \
  X(dfn, ELEM_INLINE, 0, 0, 0)                                                         \
  X(dialog, ELEM_BLOCK, 8, 0, 0)                                                       \
  X(dir, ELEM_BLOCK, 8, 0, 0)                                                          \
  X(div, ELEM_BLOCK, 0, 0, 0)                                                          \
  X(dl, ELEM_BLOCK, 8, 0, 0)                                                           \
  X(dt, ELEM_BLOCK, 4, 0, 0)                                                           \
  X(em, ELEM_INLINE, 0, 0, 0)                                                          \
  X(embed, ELEM_IMG, 0, 0, 0)                                                          \
  X(fieldset, ELEM_BLOCK, 8, 8, 0)                                                     \
  X(figcaption, ELEM_BLOCK, 0, 0, 0)                                                   \
  X(figure, ELEM_BLOCK, 8, 0, 0)                                                       \
  X(font, ELEM_INLINE, 0, 0, 0)                                                        \
  X(footer, ELEM_BLOCK, 0, 0, 0)                                                       \
  X(form, ELEM_BLOCK, 0, 0, 0)                                                         \
  X(frame, ELEM_NONE, 0, 0, 0)                                                         \
  X(frameset, ELEM_NONE, 0, 0, 0)                                                      \
  X(h1, ELEM_BLOCK, 8, 0, 28)                                                          \
  X(h2, ELEM_BLOCK, 8, 0, 24)                                                          \
  X(h3, ELEM_BLOCK, 8, 0, 20)                                                          \
  X(h4, ELEM_BLOCK, 8, 0, 18)                                                          \
  X(h5, ELEM_BLOCK, 8, 0, 16)                                                          \
  X(h6, ELEM_BLOCK, 8, 0, 14)                                                          \
  X(head, ELEM_NONE, 0, 0, 0)                                                          \
  X(header, ELEM_BLOCK, 0, 0, 0)                                                       \
  X(hgroup, ELEM_BLOCK, 0, 0, 0)                                                       \
  X(hr, ELEM_HR, 8, 0, 0)                                                              \
  X(html, ELEM_BLOCK, 0, 0, 0)                                                         \
  X(i, ELEM_INLINE, 0, 0, 0)                                                           \
  X(iframe, ELEM_IMG, 0, 0, 0)                                                         \
  X(img, ELEM_IMG, 0, 0, 0)                                                            \
  X(input, ELEM_INPUT, 0, 4, 16)                                                       \
  X(ins, ELEM_INLINE, 0, 0, 0)                                                         \
  X(kbd, ELEM_INLINE, 0, 0, 0)                                                         \
  X(label, ELEM_INLINE, 0, 0, 0)                                                       \
  X(legend, ELEM_BLOCK, 4, 0, 0)                                                       \
  X(li, ELEM_BLOCK, 2, 0, 0)                                                           \
  X(link, ELEM_NONE, 0, 0, 0)                                                          \
  X(main, ELEM_BLOCK, 0, 0, 0)                                                         \
  X(map, ELEM_NONE, 0, 0, 0)                                                           \
  X(mark, ELEM_INLINE, 0, 0, 0)                                                        \
  X(marquee, ELEM_BLOCK, 0, 0, 0)                                                      \
  X(menu, ELEM_BLOCK, 8, 0, 0)                                                         \
  X(meta, ELEM_NONE, 0, 0, 0)                                                          \
  X(meter, ELEM_INPUT, 0, 0, 16)                                                       \
  X(nav, ELEM_BLOCK, 0, 0, 0)                                                          \
  X(noframes, ELEM_NONE, 0, 0, 0)                                                      \
  X(noscript, ELEM_NONE, 0, 0, 0)                                                      \
  X(object, ELEM_IMG, 0, 0, 0)                                                         \
  X(ol, ELEM_BLOCK, 8, 0, 0)                                                           \
  X(optgroup, ELEM_NONE, 0, 0, 0)                                                      \
  X(option, ELEM_NONE, 0, 0, 0)                                                        \
  X(output, ELEM_INLINE, 0, 0, 0)                                                      \
  X(p, ELEM_BLOCK, 8, 0, 0)                                                            \
  X(param, ELEM_NONE, 0, 0, 0)                                                         \
  X(picture, ELEM_NONE, 0, 0, 0)                                                       \
  X(pre, ELEM_BLOCK, 8, 0, 13)                                                         \
  X(progress, ELEM_INPUT, 0, 0, 16)                                                    \
  X(q, ELEM_INLINE, 0, 0, 0)                                                           \
  X(rp, ELEM_INLINE, 0, 0, 0)                                                          \
  X(rt, ELEM_INLINE, 0, 0, 0)                                                          \
  X(ruby, ELEM_INLINE, 0, 0, 0)                                                        \
  X(s, ELEM_INLINE, 0, 0, 0)                                                           \
  X(samp, ELEM_INLINE, 0, 0, 0)                                                        \
  X(script, ELEM_NONE, 0, 0, 0)                                                        \
  X(search, ELEM_BLOCK, 0, 0, 0)                                                       \
  X(section, ELEM_BLOCK, 0, 0, 0)                                                      \
  X(select, ELEM_INPUT, 0, 4, 16)                                                      \
  X(slot, ELEM_NONE, 0, 0, 0)                                                          \
  X(small, ELEM_INLINE, 0, 0, 0)                                                       \
  X(source, ELEM_NONE, 0, 0, 0)                                                        \
  X(span, ELEM_INLINE, 0, 0, 0)                                                        \
  X(strike, ELEM_INLINE, 0, 0, 0)                                                      \
  X(strong, ELEM_INLINE, 0, 0, 0)                                                      \
  X(style, ELEM_NONE, 0, 0, 0)                                                         \
  X(sub, ELEM_INLINE, 0, 0, 0)                                                         \
  X(summary, ELEM_BLOCK, 0, 0, 0)                                                      \
  X(sup, ELEM_INLINE, 0, 0, 0)                                                         \
  X(table, ELEM_BLOCK, 0, 0, 0)                                                        \
  X(tbody, ELEM_BLOCK, 0, 0, 0)                                                        \
  X(td, ELEM_CELL, 2, 4, 0)                                                            \
  X(template, ELEM_NONE, 0, 0, 0)                                                      \
  X(textarea, ELEM_INPUT, 0, 4, 16)                                                    \
  X(tfoot, ELEM_BLOCK, 0, 0, 0)                                                        \
  X(th, ELEM_CELL, 2, 4, 0)                                                            \
  X(thead, ELEM_BLOCK, 0, 0, 0)                                                        \
  X(time, ELEM_INLINE, 0, 0, 0)                                                        \
  X(title, ELEM_NONE, 0, 0, 0)                                                         \
  X(tr, ELEM_ROW, 0, 0, 0)                                                             \
  X(track, ELEM_NONE, 0, 0, 0)                                                         \
  X(tt, ELEM_INLINE, 0, 0, 0)                                                          \
  X(u, ELEM_INLINE, 0, 0, 0)                                                           \
  X(ul, ELEM_BLOCK, 8, 0, 0)                                                           \
  X(var, ELEM_INLINE, 0, 0, 0)                                                         \
  X(video, ELEM_IMG, 0, 0, 0)                                                          \
  X(wbr, ELEM_INLINE, 0, 0, 0)                                                         \
  X(svg, ELEM_SVG, 0, 0, 0)                                                            \
  X(line, ELEM_SHAPE, 0, 0, 0)                                                         \
  X(rect, ELEM_SHAPE, 0, 0, 0)                                                         \
  X(circle, ELEM_SHAPE, 0, 0, 0)                                                       \
  X(polyline, ELEM_SHAPE, 0, 0, 0)                                                     \
  X(polygon, ELEM_SHAPE, 0, 0, 0)                                                      \
  X(g, ELEM_SHAPE, 0, 0, 0)                                                            \
  X(path, ELEM_SHAPE, 0, 0, 0)                                                         \
  X(text, ELEM_SHAPE, 0, 0, 0)                                                         \
  X(defs, ELEM_SHAPE, 0, 0, 0)                                                         \
  X(linearGradient, ELEM_SHAPE, 0, 0, 0)                                               \
  X(stop, ELEM_SHAPE, 0, 0, 0)                                                         \
  X(threeCanvas, ELEM_SCENE3D, 0, 0, 0)                                                \
  X(group, ELEM_OBJECT3D, 0, 0, 0)                                                     \
  X(mesh, ELEM_OBJECT3D, 0, 0, 0)                                                      \
  X(perspectiveCamera, ELEM_OBJECT3D, 0, 0, 0)                                         \
  X(orthographicCamera, ELEM_OBJECT3D, 0, 0, 0)                                        \
  X(ambientLight, ELEM_OBJECT3D, 0, 0, 0)                                              \
  X(directionalLight, ELEM_OBJECT3D, 0, 0, 0)                                          \
  X(pointLight, ELEM_OBJECT3D, 0, 0, 0)                                                \
  X(spotLight, ELEM_OBJECT3D, 0, 0, 0)                                                 \
  X(hemisphereLight, ELEM_OBJECT3D, 0, 0, 0)                                           \
  X(planeGeometry, ELEM_OBJECT3D, 0, 0, 0)                                             \
  X(boxGeometry, ELEM_OBJECT3D, 0, 0, 0)                                               \
  X(sphereGeometry, ELEM_OBJECT3D, 0, 0, 0)                                            \
  X(circleGeometry, ELEM_OBJECT3D, 0, 0, 0)                                            \
  X(ringGeometry, ELEM_OBJECT3D, 0, 0, 0)                                              \
  X(cylinderGeometry, ELEM_OBJECT3D, 0, 0, 0)                                          \
  X(coneGeometry, ELEM_OBJECT3D, 0, 0, 0)                                              \
  X(bufferGeometry, ELEM_OBJECT3D, 0, 0, 0)                                            \
  X(bufferAttribute, ELEM_OBJECT3D, 0, 0, 0)                                           \
  X(meshBasicMaterial, ELEM_OBJECT3D, 0, 0, 0)                                         \
  X(meshLambertMaterial, ELEM_OBJECT3D, 0, 0, 0)                                       \
  X(meshStandardMaterial, ELEM_OBJECT3D, 0, 0, 0)                                      \
  X(shaderMaterial, ELEM_OBJECT3D, 0, 0, 0)                                            \
  X(rawShaderMaterial, ELEM_OBJECT3D, 0, 0, 0)                                         \
  X(color, ELEM_OBJECT3D, 0, 0, 0)                                                     \
  X(fog, ELEM_OBJECT3D, 0, 0, 0)                                                       \
  X(threeLine, ELEM_OBJECT3D, 0, 0, 0)                                                 \
  X(lineSegments, ELEM_OBJECT3D, 0, 0, 0)                                              \
  X(lineLoop, ELEM_OBJECT3D, 0, 0, 0)                                                  \
  X(points, ELEM_OBJECT3D, 0, 0, 0)                                                    \
  X(lineBasicMaterial, ELEM_OBJECT3D, 0, 0, 0)                                         \
  X(pointsMaterial, ELEM_OBJECT3D, 0, 0, 0)                                            \
  X(instancedMesh, ELEM_OBJECT3D, 0, 0, 0)                                             \
  X(sprite, ELEM_OBJECT3D, 0, 0, 0)                                                    \
  X(spriteMaterial, ELEM_OBJECT3D, 0, 0, 0)                                            \
  X(lineDashedMaterial, ELEM_OBJECT3D, 0, 0, 0)                                        \
  X(skinnedMesh, ELEM_OBJECT3D, 0, 0, 0)

#endif
