# Covers: stdlib.tarfile.FilterError stdlib.tarfile.AbsolutePathError stdlib.tarfile.OutsideDestinationError stdlib.tarfile.SpecialFileError stdlib.tarfile.AbsoluteLinkError stdlib.tarfile.LinkOutsideDestinationError stdlib.tarfile.LinkFallbackError
# Reads: stdlib.tarfile.FilterError.args stdlib.tarfile.AbsolutePathError.args stdlib.tarfile.OutsideDestinationError.args stdlib.tarfile.SpecialFileError.args stdlib.tarfile.AbsoluteLinkError.args stdlib.tarfile.LinkOutsideDestinationError.args stdlib.tarfile.LinkFallbackError.args
import tarfile as tar

item = tar.TarInfo("folder/one's file")
for error in (
    tar.FilterError('strict', 3), tar.AbsolutePathError(item),
    tar.OutsideDestinationError(item, 'sibling/name'), tar.SpecialFileError(item),
    tar.AbsoluteLinkError(item), tar.LinkOutsideDestinationError(item, 'sibling/name'),
    tar.LinkFallbackError(item, 'sibling/name'),
):
    print(type(error).__name__, error.args, str(error))
    if type(error) is not tar.FilterError:
        print(error.tarinfo is item)
    error.args = ('updated',)
    print(error.args, str(error))
