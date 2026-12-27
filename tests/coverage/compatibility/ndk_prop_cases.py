"""Properties with common prefixes, long values, stable handles, serials and waits."""

import ndk_prop_setup


def declarations():
    yield from ndk_prop_setup.declarations()
    yield '#include <android/api-level.h>'
    yield '''
static unsigned order[]={3,5,6,4,1,2,7,0,8};
struct expected { unsigned index,calls,matched; };
static void collect(void *cookie,const char *key,const char *value,uint32_t serial){
    struct expected *e=cookie;
    e->calls++;
    unsigned i=e->index;
    e->matched=!strcmp(keys[i],key) && !strcmp(values[i],value) && serial==__system_property_serial(items[i]);
}
struct visit { unsigned count,matched;const prop_info *first; };
static void visit_one(const prop_info *pi,void *cookie){
    struct visit *v=cookie;
    if(v->first && !v->count){
        if(pi==v->first)v->matched++;
    }else{
        unsigned i=v->count-(v->first!=NULL);
        if(i<9 && pi==items[order[i]])v->matched++;
    }
    v->count++;
}
static int update(unsigned i,const char *value){
    return __system_property_update((prop_info *)items[i],value,strlen(value));
}
static void change_during_read(void *cookie,const char *name,const char *value,uint32_t serial){
    int *matched=cookie;
    char next[PROP_VALUE_MAX];
    *matched=serial==__system_property_serial(items[2]) && !strcmp(name,keys[2]) &&
             !update(2,"replacement") && !strcmp(value,"leaf") &&
             serial!=__system_property_serial(items[2]) &&
             __system_property_get(name,next)==11 && !strcmp(next,"replacement");
}'''


def checks():
    yield '__system_property_area_serial', 'update increments even with unchanged text', '''
        uint32_t s=__system_property_area_serial();
        ok=s==9 && !update(3,"branch") && __system_property_area_serial()==s+1 &&
           !update(4,"root") && __system_property_area_serial()==s+2;'''
    for i in range(9):
        yield '__system_property_find', f'repeated handle {i}', f'''
            ok=__system_property_find(keys[{i}])==items[{i}] && items[{i}]!=items[{(i+1)%9}];'''
        yield '__system_property_find_nth', f'trie traversal {i}', f'''
            ok=__system_property_find_nth({i})==items[order[{i}]];'''
        yield '__system_property_read_callback', f'name value serial and cookie {i}', f'''
            struct expected e={{{i},0,0}};
            __system_property_read_callback(items[{i}],collect,&e);
            ok=e.calls==1 && e.matched;'''
        if i != 5:
            yield '__system_property_get', f'length and terminator {i}', f'''
                char v[PROP_VALUE_MAX+1];memset(v,35,sizeof v);
                int n=__system_property_get(keys[{i}],v);
                ok=n==(int)strlen(values[{i}]) && !strcmp(v,values[{i}]) && v[n+1]==35;'''
        if i not in (5, 8):
            yield '__system_property_read', f'name and value boundaries {i}', f'''
                char k[PROP_NAME_MAX+1],v[PROP_VALUE_MAX+1];memset(k,35,sizeof k);memset(v,35,sizeof v);
                int n=__system_property_read(items[{i}],k,v);
                ok=n==(int)strlen(values[{i}]) && !strcmp(v,values[{i}]) && v[n+1]==35 &&
                   !strcmp(k,keys[{i}]) && k[strlen(k)+1]==35;'''
    for key in ('test.c', 'test.samples', 'Test.b', 'none', 'ndk', 'test..b'):
        yield '__system_property_find', 'absent ' + key, f'ok=__system_property_find("{key}")==NULL;'
    yield '__system_property_get', 'absent clears exactly one byte', '''
        char v[PROP_VALUE_MAX];memset(v,35,sizeof v);
        ok=!__system_property_get("absent",v) && !v[0] && v[1]==35;'''
    yield '__system_property_read', 'optional name', '''
        char v[PROP_VALUE_MAX];ok=__system_property_read(items[0],NULL,v)==5 && !strcmp(v,"alpha");'''
    yield '__system_property_find_nth', 'past end', '''
        ok=!__system_property_find_nth(9) && !__system_property_find_nth(10000);'''
    yield '__system_property_foreach', 'all handles once in trie order', '''
        struct visit v={0,0,NULL};ok=!__system_property_foreach(visit_one,&v) && v.count==9 && v.matched==9;'''
    yield '__system_property_serial', 'initial value length', '''
        ok=__system_property_serial(items[0])==(5u<<24) && __system_property_serial(items[6])==0 &&
           __system_property_serial(items[7])==((PROP_VALUE_MAX-1u)<<24);'''
    yield '__system_property_serial', 'handle survives shorter and empty updates', '''
        uint32_t s=__system_property_serial(items[1]);
        ok=!update(0,"a") && __system_property_serial(items[0])==((1u<<24)|2u) &&
           !update(0,"") && __system_property_serial(items[0])==4 && !update(0,"alpha") &&
           __system_property_serial(items[0])==((5u<<24)|6u) && __system_property_serial(items[1])==s &&
           __system_property_find(keys[0])==items[0];'''
    yield '__system_property_wait_any', 'already observed change', '''
        uint32_t before=__system_property_area_serial();
        if(update(1,"old") || __system_property_area_serial()==before)return 90;
        ok=__system_property_wait_any(before)==before+1 && !update(1,"two");'''
    for pi, read in [('NULL', '__system_property_area_serial()'), ('items[1]', '__system_property_serial(items[1])')]:
        yield '__system_property_wait', pi + ' changed before zero timeout', f'''
            struct timespec t={{0,0}};uint32_t old={read},now=71;
            ok=!update(1,"after") && __system_property_wait({pi},old,&now,&t) && now!=old &&
               now=={read} && !update(1,"two");'''
        for ns in (0, 1000000):
            yield '__system_property_wait', f'{pi} unchanged timeout {ns}', f'''
                struct timespec t={{0,{ns}}},a,b;uint32_t old={read},now=71;
                if(clock_gettime(CLOCK_MONOTONIC,&a))return 91;
                ok=!__system_property_wait({pi},old,&now,&t) && now==71 && old=={read} &&
                   !clock_gettime(CLOCK_MONOTONIC,&b) &&
                   (b.tv_sec-a.tv_sec)*1000000000LL+b.tv_nsec-a.tv_nsec>={ns};'''
    yield '__system_property_wait', 'other property does not wake handle', '''
        struct timespec t={0,0};uint32_t old=__system_property_serial(items[1]),now=71;
        ok=!update(0,"changed") && !__system_property_wait(items[1],old,&now,&t) && now==71 && !update(0,"alpha");'''

    yield '__system_property_read_callback', 'stable callback across reentrant update', '''
        int matched=0;__system_property_read_callback(items[2],change_during_read,&matched);
        ok=matched && !update(2,"leaf");'''
    yield '__system_property_read', 'deprecated name truncation', '''
        char k[PROP_NAME_MAX+1],v[PROP_VALUE_MAX];memset(k,35,sizeof k);
        ok=__system_property_read(items[8],k,v)==8 && !strcmp(v,"long key") &&
           !strncmp(k,keys[8],PROP_NAME_MAX-1) && !k[PROP_NAME_MAX-1] && k[PROP_NAME_MAX]==35;'''
    yield '__system_property_get', 'legacy read of long readonly value', '''
        char v[PROP_VALUE_MAX];
        ok=__system_property_get(keys[5],v)==50 && !strcmp(v,"Must use __system_property_read_callback() to read");'''
    yield '__system_property_foreach', 'traversal after insertion before existing keys', '''
        if(__system_property_add("a",1,"first",5))return 92;
        struct visit v={0,0,__system_property_find("a")};
        ok=v.first && !__system_property_foreach(visit_one,&v) && v.count==10 && v.matched==10 &&
           __system_property_find_nth(0)==__system_property_find("a") && __system_property_find_nth(1)==items[3];'''
    yield '__system_property_wait_any', 'global insertion wakes stale serial', '''
        uint32_t s=__system_property_area_serial();
        if(__system_property_add("key",3,"value",5) || __system_property_area_serial()==s)return 93;
        ok=__system_property_wait_any(s)==s+1 && __system_property_find("key")!=NULL;'''
    yield 'android_get_device_api_level', 'absent version property', '''
        ok=!__system_property_find("ro.build.version.sdk") && android_get_device_api_level()==-1;'''
    yield 'android_get_device_api_level', 'empty version property', '''
        const char *key="ro.build.version.sdk";
        if(__system_property_add(key,strlen(key),"",0))return 94;
        ok=__system_property_find(key) && android_get_device_api_level()==-1;'''
    for text, expected in [('0', -1), ('-1', -1), ('-13', -1), ('API', -1), ('28', 28), ('35', 35),
                           ('+31', 31), (' 32', 32), ('36abc', 36), ('10000', 10000), ('', -1)]:
        yield 'android_get_device_api_level', f'updated SDK value {text!r}', f'''
            const char *key="ro.build.version.sdk",*value="{text}";
            prop_info *item=(prop_info *)__system_property_find(key);
            if(!item || __system_property_update(item,value,strlen(value)))return 95;
            char actual[PROP_VALUE_MAX];
            if(__system_property_get(key,actual)!=(int)strlen(value) || strcmp(actual,value))return 96;
            errno=71;ok=android_get_device_api_level()=={expected} && errno==71;'''
