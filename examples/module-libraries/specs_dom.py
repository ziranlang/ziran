"""React DOM client using a real element from the host document."""
CASES = {
    'react/client': [
        ('container = fixture("dom-inputs.ts", "container")', None),
        ('root = m.createRoot(container)', None),
        ('root.render("A ZX document")', None),
        ('container.textContent', 'A ZX document'),
        ('root.render("Updated")', None),
        ('container.textContent', 'Updated'),
        ('root.unmount()', None),
        ('container.childNodes.length', 0),
        ('container.appendChild(container.ownerDocument.createTextNode("Existing"))', None),
        ('hydrated = m.hydrateRoot(container, "Existing")', None),
        ('container.textContent', 'Existing'),
        ('hydrated.render("Hydrated")', None),
        ('container.textContent', 'Hydrated'),
        ('hydrated.unmount()', None),
        ('container.childNodes.length', 0),
    ],
}
FIXTURES = {'react/client': ['examples/module-libraries/dom-inputs.ts']}
