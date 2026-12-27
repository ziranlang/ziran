"""Check option parsing and mount records from fixtures owned by the probe."""


def declarations():
    yield '#include <getopt.h>'
    yield '#include <mntent.h>'


def checks():
    start = 'optind=1; optreset=1; opterr=0; '
    for name in ('getopt', 'optind', 'optarg'):
        yield name, 'cluster, two argument forms and non-option', start + '''
            char *a[]={"prog","-ab3","-b","word","file","-a",NULL};
            ok = getopt(6,a,"ab:")=='a' && optind==1 && !optarg &&
                 getopt(6,a,"ab:")=='b' && optind==2 && !strcmp(optarg,"3") &&
                 getopt(6,a,"ab:")=='b' && optind==4 && !strcmp(optarg,"word") &&
                 getopt(6,a,"ab:")==-1 && optind==4;'''
    yield 'opterr', 'suppress and enable an invalid option diagnostic', start + """
        char *a[]={"prog","-z",NULL};
        if (!freopen("second","w+",stderr)) return 35;
        ok = getopt(2,a,"a")=='?' && !fflush(stderr) && ftell(stderr)==0;
        optind=1; optreset=1; opterr=1;
        ok = ok && getopt(2,a,"a")=='?' && !fflush(stderr) && ftell(stderr)>0;
        opterr=0; if (remove("second")) return 36;"""
    yield 'optreset', 'restart in the middle of a cluster', start + '''
        char *a[]={"prog","-ab",NULL}; ok = getopt(2,a,"ab")==97 && !optreset;
        optreset=1; ok = ok && getopt(2,a,"ab")==97 && !optreset && getopt(2,a,"ab")==98;'''
    for name in ('getopt', 'optopt'):
        yield name, 'unknown option and missing argument', start + '''
            char *a[]={"prog","-z","-b",NULL};
            ok = getopt(3,a,":ab:")=='?' && optopt=='z' && getopt(3,a,":ab:")==':' && optopt=='b';'''
    for name in ('getopt_long', 'getopt_long_only'):
        prefix = '-' if name.endswith('_only') else '--'
        call = name + '(8,a,"a",opts,&idx)'
        yield name, 'permutation, flag, abbreviated name and terminator', start + f'''
            int flag=0,idx=-1;
            struct option opts[]={{{{"color",required_argument,NULL,20}},{{"flag",no_argument,&flag,12}},{{0}}}};
            char *a[]={{"p","first","-a","{prefix}col=txt","x","{prefix}flag","--","-q",NULL}};
            ok = {call}=='a' && !optarg && {call}==20 && idx==0 && !strcmp(optarg,"txt") &&
                 {call}==0 && idx==1 && flag==12 && !optarg && {call}==-1 && optind==5 &&
                 !strcmp(a[5],"first") && !strcmp(a[6],"x") && !strcmp(a[7],"-q");'''
        call = name + '(6,a,":a",opts,NULL)'
        yield name, 'ambiguous prefix, exact match, optional and missing argument', start + f'''
            struct option opts[]={{{{"opt",optional_argument,NULL,10}},{{"options",required_argument,NULL,20}},{{0}}}};
            char *a[]={{"p","--op","--opt","--opt=val","--bad","--options",NULL}};
            ok = {call}=='?' && {call}==10 && !optarg && {call}==10 && !strcmp(optarg,"val") &&
                 {call}=='?' && {call}==':' && optind==6;'''
    yield 'getsubopt', 'flags, unknown options, embedded equals and separators', '''
        char buf[]="rw,, size=a=b, unknown=3,ro,foo="; char *p=buf,*v;
        char *tokens[]={"rw","size","foo",NULL};
        ok = getsubopt(&p,tokens,&v)==0 && !v && getsubopt(&p,tokens,&v)==1 && !strcmp(v,"a=b") &&
             getsubopt(&p,tokens,&v)==-1 && !strcmp(v,"3") && getsubopt(&p,tokens,&v)==-1 && !v &&
             getsubopt(&p,tokens,&v)==2 && v && !*v && !*p;'''
    yield 'hasmntopt', 'whole keys and values only', '''
        struct mntent e={0}; char opts[]="rwx,nosuid,size=10,ro"; e.mnt_opts=opts;
        ok = !hasmntopt(&e,"rw") && !hasmntopt(&e,"suid") && hasmntopt(&e,"size")==opts+11 &&
             hasmntopt(&e,"size=10")==opts+11 && hasmntopt(&e,"ro")==opts+19;'''
    for name in ('getmntent', 'getmntent_r', 'setmntent', 'endmntent'):
        get = 'getmntent_r(f,&entry,buf,sizeof buf)' if name.endswith('_r') else 'getmntent(f)'
        yield name, 'invalid rows, two complete records and EOF', r'''
            FILE *f=setmntent("first","w"); if(!f) return 31;
            if (fputs("# comment\nbad\nshort /x t ro\ns /d t rw,size=10 2 3\nx /a\\040b tmpfs ro 0 0\n",f)<0) return 32;
            ok = endmntent(f)==1; f=setmntent("first","r"); if(!f) return 33;
            struct mntent entry; char buf[128];''' + f'''
            struct mntent *e={get};
            ok = ok && e && !strcmp(e->mnt_fsname,"s") && !strcmp(e->mnt_dir,"/d") && !strcmp(e->mnt_type,"t") &&
                 !strcmp(e->mnt_opts,"rw,size=10") && e->mnt_freq==2 && e->mnt_passno==3;
            e={get}; ok = ok && e && !strcmp(e->mnt_dir,"/a\\\\040b") && !strcmp(e->mnt_opts,"ro") && !{get};
            if (endmntent(f)!=1 || remove("first")) return 34;'''
