# JDK 21 bootstrap and verification dependencies must remain outside the
# SDK module patch. Every other selected type is verified by JavaTypeLoader.
BOOT_CLASSES = {
    'java/io': (
        'BufferedInputStream BufferedOutputStream BufferedWriter ByteArrayInputStream '
        'Closeable DataInput DataOutput File FileDescriptor FileInputStream FileOutputStream '
        'FilterInputStream FilterOutputStream Flushable IOException InputStream '
        'ObjectStreamField OutputStream OutputStreamWriter PrintStream RandomAccessFile '
        'Serializable Writer'
    ).split(),
    'java/lang': (
        'Appendable ArithmeticException ArrayStoreException AutoCloseable Boolean '
        'BootstrapMethodError Byte CharSequence Character Class ClassCastException ClassLoader '
        'ClassNotFoundException Cloneable Comparable Double Enum Error Exception Float '
        'IllegalArgumentException IllegalMonitorStateException IllegalStateException '
        'IncompatibleClassChangeError Integer InternalError Iterable LinkageError Long Math '
        'NoClassDefFoundError NoSuchFieldException NoSuchMethodError NoSuchMethodException '
        'NullPointerException Number Object OutOfMemoryError Readable Record '
        'ReflectiveOperationException Runnable Runtime RuntimeException RuntimePermission '
        'SecurityManager Short StackOverflowError StackTraceElement StackWalker$StackFrame '
        'StackWalker StrictMath String StringBuffer StringBuilder System Thread$State '
        'Thread$UncaughtExceptionHandler Thread ThreadGroup ThreadLocal Throwable '
        'VirtualMachineError Void'
    ).split(),
    'java/lang/annotation': (
        'Annotation'
    ).split(),
    'java/lang/invoke': (
        'CallSite ConstantCallSite MethodHandle MethodHandleInfo MethodHandles$Lookup '
        'MethodHandles MethodType MutableCallSite TypeDescriptor$OfField '
        'TypeDescriptor$OfMethod TypeDescriptor VarHandle$AccessMode VarHandle '
        'VolatileCallSite'
    ).split(),
    'java/lang/reflect': (
        'AccessibleObject AnnotatedElement Array Constructor Executable Field '
        'GenericDeclaration Member Method Modifier Parameter RecordComponent Type'
    ).split(),
    'java/lang/runtime': [],
    'java/net': (
        'URI URL URLConnection URLStreamHandler URLStreamHandlerFactory'
    ).split(),
    'java/nio': (
        'Buffer ByteBuffer ByteOrder CharBuffer LongBuffer MappedByteBuffer'
    ).split(),
    'java/nio/charset': (
        'Charset CharsetEncoder CoderResult CodingErrorAction'
    ).split(),
    'java/nio/file': (
        'CopyOption DirectoryStream$Filter DirectoryStream FileSystem FileSystems '
        'FileVisitOption Files LinkOption OpenOption Path Paths SecureDirectoryStream '
        'StandardOpenOption Watchable'
    ).split(),
    'java/nio/file/attribute': (
        'AttributeView BasicFileAttributeView BasicFileAttributes DosFileAttributeView '
        'DosFileAttributes FileAttribute FileAttributeView FileTime PosixFileAttributes '
        'UserDefinedFileAttributeView'
    ).split(),
    'java/nio/file/spi': (
        'FileSystemProvider'
    ).split(),
    'java/security': (
        'AccessControlContext AccessController AllPermission BasicPermission CodeSource '
        'GeneralSecurityException Guard Key Permission PermissionCollection Permissions '
        'Principal PrivateKey PrivilegedAction PrivilegedExceptionAction ProtectionDomain '
        'PublicKey SecureClassLoader UnresolvedPermission'
    ).split(),
    'java/security/acl': [],
    'java/util': (
        'AbstractCollection AbstractList AbstractMap AbstractSet ArrayDeque ArrayList Arrays '
        'Collection Collections Comparator Date Deque Dictionary EnumMap EnumSet Enumeration '
        'EventListener EventListenerProxy EventObject HashMap HashSet Hashtable HexFormat '
        'IdentityHashMap Iterator LinkedHashMap LinkedHashSet List ListIterator Map$Entry Map '
        'Objects Optional Properties Queue RandomAccess SequencedCollection SequencedMap '
        'SequencedSet Set Spliterator$OfDouble Spliterator$OfInt Spliterator$OfLong '
        'Spliterator$OfPrimitive Spliterator Spliterators WeakHashMap'
    ).split(),
    'java/util/concurrent': (
        'ConcurrentHashMap$KeySetView ConcurrentHashMap ConcurrentMap CopyOnWriteArrayList '
        'ForkJoinPool$ManagedBlocker ForkJoinWorkerThread ThreadFactory TimeUnit'
    ).split(),
    'java/util/concurrent/atomic': (
        'AtomicInteger AtomicLong'
    ).split(),
    'java/util/concurrent/locks': (
        'AbstractOwnableSynchronizer AbstractQueuedSynchronizer$ConditionObject '
        'AbstractQueuedSynchronizer Condition Lock LockSupport ReadWriteLock ReentrantLock '
        'ReentrantReadWriteLock$ReadLock ReentrantReadWriteLock$WriteLock '
        'ReentrantReadWriteLock'
    ).split(),
    'java/util/function': (
        'BiConsumer BiFunction BiPredicate BinaryOperator Consumer Function IntFunction '
        'Predicate Supplier'
    ).split(),
    'java/util/jar': (
        'JarFile Manifest'
    ).split(),
    'java/util/regex': [],
    'java/util/stream': (
        'BaseStream Collector$Characteristics Collector Collectors Stream StreamSupport'
    ).split(),
    'java/util/zip': (
        'Inflater InflaterInputStream ZipEntry ZipFile'
    ).split(),
}


def patchable(owner):
    package, _, name = owner.rpartition('/')
    return package in BOOT_CLASSES and name not in BOOT_CLASSES[package]
