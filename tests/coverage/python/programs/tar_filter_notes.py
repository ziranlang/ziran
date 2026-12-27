# Covers: stdlib.tarfile.FilterError stdlib.tarfile.AbsolutePathError stdlib.tarfile.OutsideDestinationError stdlib.tarfile.SpecialFileError stdlib.tarfile.AbsoluteLinkError stdlib.tarfile.LinkOutsideDestinationError stdlib.tarfile.LinkFallbackError
# Calls: stdlib.tarfile.FilterError.add_note stdlib.tarfile.FilterError.with_traceback stdlib.tarfile.AbsolutePathError.add_note stdlib.tarfile.AbsolutePathError.with_traceback stdlib.tarfile.OutsideDestinationError.add_note stdlib.tarfile.OutsideDestinationError.with_traceback stdlib.tarfile.SpecialFileError.add_note stdlib.tarfile.SpecialFileError.with_traceback stdlib.tarfile.AbsoluteLinkError.add_note stdlib.tarfile.AbsoluteLinkError.with_traceback stdlib.tarfile.LinkOutsideDestinationError.add_note stdlib.tarfile.LinkOutsideDestinationError.with_traceback stdlib.tarfile.LinkFallbackError.add_note stdlib.tarfile.LinkFallbackError.with_traceback
import tarfile as tar

item = tar.TarInfo("folder/one's file")
for error in (
    tar.FilterError('strict', 3), tar.AbsolutePathError(item),
    tar.OutsideDestinationError(item, 'sibling/name'), tar.SpecialFileError(item),
    tar.AbsoluteLinkError(item), tar.LinkOutsideDestinationError(item, 'sibling/name'),
    tar.LinkFallbackError(item, 'sibling/name'),
):
    try:
        raise error
    except tar.FilterError as caught:
        print(type(caught).__name__, isinstance(caught, tar.TarError), caught is error)
        print(caught.add_note('member was rejected'), caught.__notes__)
        print(caught.with_traceback(None) is caught, caught.__traceback__)
