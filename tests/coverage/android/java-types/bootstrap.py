# Exclude classes whose Android definitions prevent the reference JVM from
# starting or reading the patch. A class loaded during startup can still
# work here, for example when the VM needs only its interface identity.
# JavaTypeLoader verifies the origin and bytes of every selected class.
BOOT_CLASSES = {
    'java/io': (
        'BufferedInputStream BufferedOutputStream BufferedWriter ByteArrayInputStream File '
        'FileDescriptor FileInputStream FileOutputStream FilterInputStream FilterOutputStream '
        'InputStream ObjectStreamField OutputStream OutputStreamWriter PrintStream '
        'RandomAccessFile Writer'
    ).split(),
    'java/lang': (
        'Boolean Byte Character Class ClassLoader Double Enum Exception Float Integer '
        'Iterable Long Math Number Object Record Runtime RuntimePermission Short StackTraceElement '
        'StrictMath String StringBuffer StringBuilder System Thread ThreadGroup '
        'ThreadLocal Throwable VirtualMachineError Void'
    ).split(),
    'java/lang/annotation': [],
    'java/lang/invoke': (
        'CallSite ConstantCallSite MethodHandle MethodHandles$Lookup MethodHandles MethodType '
        'MutableCallSite VarHandle$AccessMode VarHandle VolatileCallSite'
    ).split(),
    'java/lang/ref': (
        'Cleaner PhantomReference Reference ReferenceQueue SoftReference WeakReference'
    ).split(),
    'java/lang/reflect': (
        'AccessibleObject AnnotatedElement Array Constructor Executable Field Method Modifier '
        'Parameter RecordComponent'
    ).split(),
    'java/lang/runtime': [],
    'java/net': 'URI URL URLStreamHandler'.split(),
    'java/nio': 'Buffer ByteBuffer ByteOrder CharBuffer LongBuffer MappedByteBuffer'.split(),
    'java/nio/charset': 'Charset CharsetEncoder CoderResult CodingErrorAction'.split(),
    'java/nio/file': (
        'FileSystem FileSystems FileVisitOption Files LinkOption Path Paths StandardOpenOption'
    ).split(),
    'java/nio/file/attribute': 'FileTime'.split(),
    'java/nio/file/spi': 'FileSystemProvider'.split(),
    'java/security': (
        'AccessControlContext AccessController AllPermission BasicPermission CodeSource '
        'Permission PermissionCollection Permissions ProtectionDomain SecureClassLoader'
    ).split(),
    'java/security/acl': [],
    'java/util': (
        'AbstractCollection AbstractList AbstractMap AbstractSet ArrayDeque ArrayList Arrays '
        'Collection Collections Dictionary EnumMap EnumSet HashMap HashSet Hashtable HexFormat '
        'IdentityHashMap Iterator LinkedHashMap LinkedHashSet List Map Objects Optional '
        'Properties Set Spliterator Spliterators WeakHashMap'
    ).split(),
    'java/util/concurrent': (
        'ConcurrentHashMap$KeySetView ConcurrentHashMap CopyOnWriteArrayList TimeUnit'
    ).split(),
    'java/util/concurrent/atomic': 'AtomicInteger AtomicLong'.split(),
    'java/util/concurrent/locks': (
        'AbstractOwnableSynchronizer AbstractQueuedSynchronizer$ConditionObject '
        'AbstractQueuedSynchronizer LockSupport ReentrantLock ReentrantReadWriteLock$ReadLock '
        'ReentrantReadWriteLock$WriteLock ReentrantReadWriteLock'
    ).split(),
    'java/util/function': [],
    'java/util/jar': [],
    'java/util/regex': [],
    'java/util/stream': 'Collectors StreamSupport'.split(),
    'java/util/zip': 'Inflater InflaterInputStream ZipEntry ZipFile'.split(),
}


def patchable(owner):
    package, _, name = owner.rpartition('/')
    return package in BOOT_CLASSES and name not in BOOT_CLASSES[package]
