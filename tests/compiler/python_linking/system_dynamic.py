from importlib import import_module

name = 's' + 'ys'
module = import_module(name)
print(module.__name__, module.version_info[:2], module.modules[name] is module)
