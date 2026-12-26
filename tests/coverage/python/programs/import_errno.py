# Covers: stdlib.errno stdlib.errno.E2BIG stdlib.errno.EACCES stdlib.errno.EADDRINUSE stdlib.errno.EADDRNOTAVAIL stdlib.errno.EADV stdlib.errno.EAFNOSUPPORT stdlib.errno.EAGAIN stdlib.errno.EALREADY stdlib.errno.EBADE stdlib.errno.EBADF stdlib.errno.EBADFD stdlib.errno.EBADMSG stdlib.errno.EBADR stdlib.errno.EBADRQC stdlib.errno.EBADSLT stdlib.errno.EBFONT stdlib.errno.EBUSY stdlib.errno.ECANCELED stdlib.errno.ECHILD stdlib.errno.ECHRNG stdlib.errno.ECOMM stdlib.errno.ECONNABORTED stdlib.errno.ECONNREFUSED stdlib.errno.ECONNRESET stdlib.errno.EDEADLK stdlib.errno.EDEADLOCK stdlib.errno.EDESTADDRREQ stdlib.errno.EDOM stdlib.errno.EDOTDOT stdlib.errno.EDQUOT stdlib.errno.EEXIST stdlib.errno.EFAULT stdlib.errno.EFBIG stdlib.errno.EHOSTDOWN stdlib.errno.EHOSTUNREACH stdlib.errno.EIDRM stdlib.errno.EILSEQ stdlib.errno.EINPROGRESS stdlib.errno.EINTR stdlib.errno.EINVAL stdlib.errno.EIO stdlib.errno.EISCONN stdlib.errno.EISDIR stdlib.errno.EISNAM stdlib.errno.EKEYEXPIRED stdlib.errno.EKEYREJECTED stdlib.errno.EKEYREVOKED stdlib.errno.EL2HLT stdlib.errno.EL2NSYNC stdlib.errno.EL3HLT stdlib.errno.EL3RST stdlib.errno.ELIBACC stdlib.errno.ELIBBAD stdlib.errno.ELIBEXEC stdlib.errno.ELIBMAX stdlib.errno.ELIBSCN stdlib.errno.ELNRNG stdlib.errno.ELOOP stdlib.errno.EMEDIUMTYPE stdlib.errno.EMFILE stdlib.errno.EMLINK stdlib.errno.EMSGSIZE stdlib.errno.EMULTIHOP stdlib.errno.ENAMETOOLONG stdlib.errno.ENAVAIL stdlib.errno.ENETDOWN stdlib.errno.ENETRESET stdlib.errno.ENETUNREACH stdlib.errno.ENFILE stdlib.errno.ENOANO stdlib.errno.ENOBUFS stdlib.errno.ENOCSI stdlib.errno.ENODATA stdlib.errno.ENODEV stdlib.errno.ENOENT stdlib.errno.ENOEXEC stdlib.errno.ENOKEY stdlib.errno.ENOLCK stdlib.errno.ENOLINK stdlib.errno.ENOMEDIUM stdlib.errno.ENOMEM stdlib.errno.ENOMSG stdlib.errno.ENONET stdlib.errno.ENOPKG stdlib.errno.ENOPROTOOPT stdlib.errno.ENOSPC stdlib.errno.ENOSR stdlib.errno.ENOSTR stdlib.errno.ENOSYS stdlib.errno.ENOTBLK stdlib.errno.ENOTCONN stdlib.errno.ENOTDIR stdlib.errno.ENOTEMPTY stdlib.errno.ENOTNAM stdlib.errno.ENOTRECOVERABLE stdlib.errno.ENOTSOCK stdlib.errno.ENOTSUP stdlib.errno.ENOTTY stdlib.errno.ENOTUNIQ stdlib.errno.ENXIO stdlib.errno.EOPNOTSUPP stdlib.errno.EOVERFLOW stdlib.errno.EOWNERDEAD stdlib.errno.EPERM stdlib.errno.EPFNOSUPPORT stdlib.errno.EPIPE stdlib.errno.EPROTO stdlib.errno.EPROTONOSUPPORT stdlib.errno.EPROTOTYPE stdlib.errno.ERANGE stdlib.errno.EREMCHG stdlib.errno.EREMOTE stdlib.errno.EREMOTEIO stdlib.errno.ERESTART stdlib.errno.ERFKILL stdlib.errno.EROFS stdlib.errno.ESHUTDOWN stdlib.errno.ESOCKTNOSUPPORT stdlib.errno.ESPIPE stdlib.errno.ESRCH stdlib.errno.ESRMNT stdlib.errno.ESTALE stdlib.errno.ESTRPIPE stdlib.errno.ETIME stdlib.errno.ETIMEDOUT stdlib.errno.ETOOMANYREFS stdlib.errno.ETXTBSY stdlib.errno.EUCLEAN stdlib.errno.EUNATCH stdlib.errno.EUSERS stdlib.errno.EWOULDBLOCK stdlib.errno.EXDEV stdlib.errno.EXFULL stdlib.errno.errorcode
import errno
from errno import errorcode as names, ENOENT

print(errno.__name__, hasattr(errno, '__all__'), names is errno.errorcode)
print(ENOENT, names[ENOENT], len(names), names.get(0))
for number, name in names.items():
    print(number, name, getattr(errno, name))

# Look up each public code directly, including aliases absent from the reverse map.
for code in (
    errno.E2BIG, errno.EACCES, errno.EADDRINUSE, errno.EADDRNOTAVAIL, errno.EADV,
    errno.EAFNOSUPPORT, errno.EAGAIN, errno.EALREADY, errno.EBADE, errno.EBADF,
    errno.EBADFD, errno.EBADMSG, errno.EBADR, errno.EBADRQC, errno.EBADSLT, errno.EBFONT,
    errno.EBUSY, errno.ECANCELED, errno.ECHILD, errno.ECHRNG, errno.ECOMM,
    errno.ECONNABORTED, errno.ECONNREFUSED, errno.ECONNRESET, errno.EDEADLK,
    errno.EDEADLOCK, errno.EDESTADDRREQ, errno.EDOM, errno.EDOTDOT, errno.EDQUOT,
    errno.EEXIST, errno.EFAULT, errno.EFBIG, errno.EHOSTDOWN, errno.EHOSTUNREACH,
    errno.EIDRM, errno.EILSEQ, errno.EINPROGRESS, errno.EINTR, errno.EINVAL, errno.EIO,
    errno.EISCONN, errno.EISDIR, errno.EISNAM, errno.EKEYEXPIRED, errno.EKEYREJECTED,
    errno.EKEYREVOKED, errno.EL2HLT, errno.EL2NSYNC, errno.EL3HLT, errno.EL3RST,
    errno.ELIBACC, errno.ELIBBAD, errno.ELIBEXEC, errno.ELIBMAX, errno.ELIBSCN,
    errno.ELNRNG, errno.ELOOP, errno.EMEDIUMTYPE, errno.EMFILE, errno.EMLINK,
    errno.EMSGSIZE, errno.EMULTIHOP, errno.ENAMETOOLONG, errno.ENAVAIL, errno.ENETDOWN,
    errno.ENETRESET, errno.ENETUNREACH, errno.ENFILE, errno.ENOANO, errno.ENOBUFS,
    errno.ENOCSI, errno.ENODATA, errno.ENODEV, errno.ENOENT, errno.ENOEXEC, errno.ENOKEY,
    errno.ENOLCK, errno.ENOLINK, errno.ENOMEDIUM, errno.ENOMEM, errno.ENOMSG,
    errno.ENONET, errno.ENOPKG, errno.ENOPROTOOPT, errno.ENOSPC, errno.ENOSR,
    errno.ENOSTR, errno.ENOSYS, errno.ENOTBLK, errno.ENOTCONN, errno.ENOTDIR,
    errno.ENOTEMPTY, errno.ENOTNAM, errno.ENOTRECOVERABLE, errno.ENOTSOCK, errno.ENOTSUP,
    errno.ENOTTY, errno.ENOTUNIQ, errno.ENXIO, errno.EOPNOTSUPP, errno.EOVERFLOW,
    errno.EOWNERDEAD, errno.EPERM, errno.EPFNOSUPPORT, errno.EPIPE, errno.EPROTO,
    errno.EPROTONOSUPPORT, errno.EPROTOTYPE, errno.ERANGE, errno.EREMCHG, errno.EREMOTE,
    errno.EREMOTEIO, errno.ERESTART, errno.ERFKILL, errno.EROFS, errno.ESHUTDOWN,
    errno.ESOCKTNOSUPPORT, errno.ESPIPE, errno.ESRCH, errno.ESRMNT, errno.ESTALE,
    errno.ESTRPIPE, errno.ETIME, errno.ETIMEDOUT, errno.ETOOMANYREFS, errno.ETXTBSY,
    errno.EUCLEAN, errno.EUNATCH, errno.EUSERS, errno.EWOULDBLOCK, errno.EXDEV,
    errno.EXFULL,
):
    print(code, errno.errorcode[code], getattr(errno, errno.errorcode[code]) == code)
