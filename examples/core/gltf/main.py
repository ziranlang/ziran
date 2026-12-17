import binding as gltf

doc = '{"asset":{"version":"2.0"},"nodes":[{"name":"Root"}]}'
model = gltf.inspect(gltf.encodeUtf8(doc))
if model.ok:
    print(model.nodes)
else:
    print(model.error)
