// Paths in the catalog are UTF-8. Convert only at the Windows filesystem boundary.
static char *concat(const char *a,const char *b){
    size_t m=strlen(a),n=strlen(b);
    char *dst=malloc(m+n+1);
    if(dst){memcpy(dst,a,m);memcpy(dst+m,b,n+1);}
    return dst;
}

enum { HOST_MISSING=-1, HOST_DIRECTORY=0, HOST_FILE=1 };

#ifdef _WIN32
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
static wchar_t *wide(const char *src,U encoding){
    int n=MultiByteToWideChar(encoding,MB_ERR_INVALID_CHARS,src,-1,NULL,0);
    if(!n || n>32760)return NULL;
    wchar_t *v=malloc(n*sizeof *v);
    if(v)MultiByteToWideChar(encoding,MB_ERR_INVALID_CHARS,src,-1,v,n);
    return v;
}
static char *narrow(const wchar_t *src,U encoding){
    BOOL bad=0,*flag=encoding==CP_UTF8?NULL:&bad;
    int n=WideCharToMultiByte(encoding,0,src,-1,NULL,0,NULL,flag);
    if(!n || bad)return NULL;
    char *v=malloc(n);
    if(v)WideCharToMultiByte(encoding,0,src,-1,v,n,NULL,flag);
    return v;
}
static wchar_t *full_path(const char *a,const char *b){
    char *joined=concat(a,b);
    if(!joined)return NULL;
    for(char *p=joined;*p;p++)if(*p=='/')*p='\\';
    wchar_t *r=wide(joined,CP_UTF8);
    free(joined);return r;
}
static bool root_path(void){
    HMODULE m=NULL;
    wchar_t path[2048];
    if(!GetModuleHandleExW(6,(const wchar_t*)&root_path,&m))return false;
    U n=GetModuleFileNameW(m,path,2048);
    if(!n||n>1950)return false;
    wchar_t *p=wcsrchr(path,'\\');
    if(!p)return false;
    wcscpy(p+1,L"mods");
    CreateDirectoryW(path,NULL);
    wcscat(path,L"\\");
    char *utf=narrow(path,CP_UTF8);
    if(!utf)return false;
    if(!strncmp(utf,"\\\\?\\",4))library_path=utf;
    else {
        library_path=!strncmp(utf,"\\\\",2)?concat("\\\\?\\UNC\\",utf+2):concat("\\\\?\\",utf);
        free(utf);
    }
    return library_path!=NULL;
}

static FILE *open_host_file(const char *path){
    wchar_t *name=full_path(path,"");
    FILE *file=name?_wfopen(name,L"rb"):NULL;
    free(name);
    return file;
}
#define seek_host_file _fseeki64
#define tell_host_file _ftelli64

static int host_kind(const char *path){
    wchar_t *name=full_path(path,"");
    if(!name)return HOST_MISSING;
    size_t length=wcslen(name);
    if(length && name[length-1]==L'\\')name[length-1]=0;
    DWORD flags=GetFileAttributesW(name);
    free(name);
    if(flags==INVALID_FILE_ATTRIBUTES || (flags&FILE_ATTRIBUTE_REPARSE_POINT))return HOST_MISSING;
    return flags&FILE_ATTRIBUTE_DIRECTORY?HOST_DIRECTORY:HOST_FILE;
}

static void host_identity(const char *path,Package *p){
    wchar_t *name=full_path(path,"");
    if(!name)return;
    size_t length=wcslen(name);
    if(length && name[length-1]==L'\\')name[length-1]=0;
    HANDLE h=CreateFileW(name,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                         NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,NULL);
    free(name);
    if(h==INVALID_HANDLE_VALUE)return;
    BY_HANDLE_FILE_INFORMATION info;
    if(GetFileInformationByHandle(h,&info)){
        p->volume=info.dwVolumeSerialNumber;
        p->inode=((uint64_t)info.nFileIndexHigh<<32)|info.nFileIndexLow;
    }
    CloseHandle(h);
}

static void *map_host_file(const char *path,uint64_t *size){
    wchar_t *name=full_path(path,"");
    if(!name)return NULL;
    HANDLE file=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    free(name);
    if(file==INVALID_HANDLE_VALUE)return NULL;
    void *data=NULL;
    LARGE_INTEGER bytes;
    if(GetFileSizeEx(file,&bytes) && bytes.QuadPart>0 && bytes.QuadPart<=512ll*1024*1024){
        HANDLE view=CreateFileMappingW(file,NULL,PAGE_READONLY,0,0,NULL);
        if(view){
            data=MapViewOfFile(view,FILE_MAP_READ,0,0,0);
            CloseHandle(view);
        }
        if(data)*size=bytes.QuadPart;
    }
    CloseHandle(file);
    return data;
}
static void unmap_host_file(void *data,uint64_t size){
    (void)size;
    UnmapViewOfFile(data);
}

static char *forge_path(const char *path){
    wchar_t *name=full_path(path,"");
    char *utf8=name?narrow(name,CP_UTF8):NULL;
    free(name);
    return utf8;
}

#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static bool root_path(void){
    // Android dlopens an unlinked staged copy, so dladdr does not describe the
    // user's mod directory. Use the same root as Relink's mod discovery.
    const char *(*get_root)(void)=(void *)host_symbol("runtime_mods_dir");
    const char *root=get_root?get_root():NULL;
    if(!root || !*root)return false;
    char *path=concat(root,"/hunter-wardrobe/mods");
    if(!path)return false;
    if(mkdir(path,0775) && errno!=EEXIST){free(path);return false;}
    struct stat info;
    if(lstat(path,&info) || !S_ISDIR(info.st_mode)){free(path);return false;}
    library_path=concat(path,"/");
    free(path);
    return library_path!=NULL;
}
static FILE *open_host_file(const char *path){
    return fopen(path,"rb");
}
#define seek_host_file fseeko
#define tell_host_file ftello

static int host_kind(const char *path){
    struct stat info;
    if(lstat(path,&info))return HOST_MISSING;
    if(S_ISDIR(info.st_mode))return HOST_DIRECTORY;
    return S_ISREG(info.st_mode)?HOST_FILE:HOST_MISSING;
}

static void host_identity(const char *path,Package *p){
    struct stat info;
    if(stat(path,&info)==0 && S_ISDIR(info.st_mode)){
        p->volume=(U)info.st_dev;
        p->inode=info.st_ino;
    }
}

static void *map_host_file(const char *path,uint64_t *size){
    int file=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(file<0)return NULL;
    struct stat info;
    void *data=MAP_FAILED;
    if(!fstat(file,&info) && S_ISREG(info.st_mode) && info.st_size>0 && info.st_size<=512ll*1024*1024){
        data=mmap(NULL,(size_t)info.st_size,PROT_READ,MAP_PRIVATE,file,0);
        if(data!=MAP_FAILED)*size=info.st_size;
    }
    close(file);
    return data==MAP_FAILED?NULL:data;
}
static void unmap_host_file(void *data,uint64_t size){
    munmap(data,(size_t)size);
}

static char *forge_path(const char *path){
    return realpath(path,NULL);
}
#endif
