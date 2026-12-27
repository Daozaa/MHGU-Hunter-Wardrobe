#ifdef _WIN32
// Relink bda3906c uses CRT rename even for replacement, which fails on
// existing files under Windows. Commit in the DLL's own data directory.
#include <wchar.h>
static bool data_path(wchar_t *out,const char *path){
    HMODULE module=NULL;
    if(!GetModuleHandleExW(6,(const wchar_t*)&data_path,&module))return false;
    unsigned n=GetModuleFileNameW(module,out,1024);
    if(!n || n>=930 || strlen(path)>62 || strpbrk(path,"/\\:") || strstr(path,".."))return false;
    wchar_t *name=wcsrchr(out,L'\\');
    if(!name)return false;
    wcscpy(name+1,L"data");
    CreateDirectoryW(out,NULL);
    name+=5;*name++=L'\\';
    while(*path)*name++=(unsigned char)*path++;
    *name=0;return true;
}
static void *disk_read(const char *path, unsigned *size) {
    wchar_t name[1024];
    if (!data_path(name, path)) return NULL;
    FILE *f = _wfopen(name, L"rb");
    if (!f) return NULL;
    void *data = NULL;
    if (!_fseeki64(f, 0, SEEK_END)) {
        int64_t length = _ftelli64(f);
        if (length >= 0 && length <= UINT32_MAX && !_fseeki64(f, 0, SEEK_SET)) {
            data = malloc(length ? (size_t)length : 1);
            if (data && fread(data, 1, (size_t)length, f) == (size_t)length) *size = (unsigned)length;
            else { free(data); data = NULL; }
        }
    }
    fclose(f);
    return data;
}
static bool disk_write(const char *path,const void *from,unsigned size){
    wchar_t name[1024],tmp[1080];
    if(!data_path(name,path))return false;
    swprintf(tmp,1080,L"%ls.%lu.tmp",name,GetCurrentProcessId());
    FILE *f=_wfopen(tmp,L"wb");if(!f)return false;
    bool ok=fwrite(from,1,size,f)==size;
    if(fclose(f)!=0)ok=false;
    // MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH
    if(ok && MoveFileExW(tmp,name,9))return true;
    _wremove(tmp);return false;
}
#else
static void *disk_read(const char *path, unsigned *size) {
    void *data = NULL;
    int length = 0;
    if (rm.data_read(api, path, &data, &length, INT32_MAX)) return NULL;
    *size = length;
    return data;
}
static bool disk_write(const char *path,const void *from,unsigned size){
    return rm.data_write(api,path,from,(int)size)==0;
}
#endif
static bool storage_mount(void){return api!=NULL;}
// Two generations: an interrupted write never invalidates the most recent
// good record. Check the length, format, generation and payload on read.
typedef struct { unsigned magic, serial, check; } ConfigHeader;
static unsigned disk_check(const ConfigHeader *h,unsigned size) {
    const uint8_t *p=(const uint8_t *)(h+1);
    unsigned v=h->magic ^ h->serial ^ size;
    for (unsigned j=0;j<size-sizeof(*h);++j) v=(v^p[j])*16777619u;
    return v;
}
static void disk_free(void *data) {
#ifdef _WIN32
    free(data);
#else
    if (data) rm.asset_free(data);
#endif
}
typedef bool (*RecordFormat)(const ConfigHeader *, unsigned);
static ConfigHeader *record_read(const char *path, unsigned *size) {
    ConfigHeader *h = disk_read(path, size);
    if (h && *size >= sizeof *h && h->check == disk_check(h, *size)) return h;
    disk_free(h);
    return NULL;
}
static ConfigHeader *record_load(const char *const paths[2], RecordFormat format) {
    ConfigHeader *best = NULL;
    for (unsigned slot = 0; slot < 2; slot++) {
        unsigned size = 0;
        ConfigHeader *h = record_read(paths[slot], &size);
        if (h && format(h, size) && (!best || (int32_t)(h->serial-best->serial)>0)) {
            disk_free(best);
            best = h;
        } else disk_free(h);
    }
    return best;
}
static bool record_commit(const char *const paths[2], ConfigHeader *h, unsigned size, unsigned magic) {
    h->magic = magic;
    h->serial++;
    h->check = disk_check(h, size);
    const char *path = paths[h->serial & 1];
    if (disk_write(path, h, size)) {
        unsigned length = 0;
        ConfigHeader *verify = record_read(path, &length);
        bool ok = verify && length == size && !memcmp(verify, h, size);
        disk_free(verify);
        if (ok) return true;
    }
    h->serial--;
    return false;
}
