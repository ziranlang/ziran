# Covers: ClassDef
log = []

def name(tag):
    log.append('load ' + tag)
    def apply(cls):
        log.append('apply ' + tag)
        cls.tag = tag
        return cls
    return apply

@name('outer')
@name('inner')
class Record:
    def label(self):
        return type(self).tag

print(log, Record().label())
