// Only the embedded, build-time validated file table supplies install paths.
// Neither a remote archive nor a saved policy can supply filenames here.
#include "bundle.h"
#include "storage.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#ifdef PS5
#define LIBRARY "/data/homebrew"
#else
#define LIBRARY "./homebrew"
#endif
#define STAGE ROOT "/title.new"
#define BACKUP ROOT "/title.old"
#define MARKER ".netblocker-owner"
#define CAP 384
#define STORE_FILE "assets/netBlocker-store.txt"
static const char *folders[]={"assets","sce_module","sce_sys",NULL};

static bool join(char *out,const char *base,const char *rel) {
    int n=snprintf(out,CAP,"%s/%s",base,rel);
    return n>0 && n<CAP;
}
// Even a damaged or unreadable store marker must prevent automatic swaps.
bool store_dashboard(void) {
    char dir[CAP],file[CAP];
    return !join(dir,LIBRARY,nb_title) || !join(file,dir,STORE_FILE) || !nb_absent(file);
}
static bool owned(const char *dir) {
    char path[CAP],id[TITLE];
    size_t len=strlen(nb_title);
    return nb_dir(dir) && join(path,dir,MARKER) && len<sizeof id &&
           nb_read(path,id,len) && !memcmp(id,nb_title,len);
}
static bool known(const char *name) {
    for(size_t i=0;i<nb_count;i++) if(!strcmp(name,nb_assets[i].path)) return true;
    return !strcmp(name,"assets/gamecontrollerdb.txt");
}
// A new release may remove an optional file. Never recursively delete an
// unrecognized file or traverse links, even inside a previously managed title.
static bool inspect(const char *dir,const char *sub,bool remove_files) {
    char path[CAP],base[CAP],rel[CAP];
    if(!join(base,dir,sub)) return false;
    if(*sub && nb_absent(base)) return true;
    if(!nb_dir(base)) return false;
    DIR *d=opendir(base);
    if(!d) return false;
    bool ok=true;
    struct dirent *e;
    while(ok) {
        errno=0;
        e=readdir(d);
        if(!e) {ok=errno==0;break;}
        const char *name=e->d_name;
        if(!strcmp(name,".") || !strcmp(name,"..")) continue;
        if(!*sub) {
            if(!strcmp(name,MARKER)) continue;
            bool folder=false;
            for(int i=0;folders[i];i++) if(!strcmp(folders[i],name)) folder=true;
            if(folder) continue;
        }
        size_t n;
        ok=join(path,base,name) && (!*sub || join(rel,sub,name)) &&
           known(*sub?rel:name) && nb_regular(path,SIZE_MAX,&n);
        if(ok && remove_files) ok=!unlink(path);
    }
    closedir(d);
    return ok;
}
static bool managed(const char *dir) {
    if(!owned(dir) || !inspect(dir,"",false)) return false;
    for(int i=0;folders[i];i++) if(!inspect(dir,folders[i],false)) return false;
    return true;
}
bool managed_dashboard(void) {
    char dir[CAP];
    return join(dir,LIBRARY,nb_title) && !store_dashboard() && managed(dir);
}
static bool clear_scratch(const char *dir) {
    if(nb_absent(dir)) return true;
    if(!nb_dir(dir)) return false;
    if(!rmdir(dir)) return true; // Interrupted between mkdir and marker creation.
    if(!managed(dir)) return false;
    char path[CAP];
    for(int i=0;folders[i];i++) {
        if(!inspect(dir,folders[i],true) || !join(path,dir,folders[i])) return false;
        if(!nb_absent(path) && rmdir(path)) return false;
    }
    return inspect(dir,"",true) && join(path,dir,MARKER) && !unlink(path) && !rmdir(dir);
}
// The title loader needs execute permission on loadable modules as well
// as eboot.bin. Keep artwork, metadata and notices non-executable.
static mode_t asset_mode(const char *path) {
    if(!strcmp(path,"eboot.bin")) return 0755;
    const char *ext=strrchr(path,'.');
    if(!strncmp(path,"sce_module/",11) && ext &&
       (!strcasecmp(ext,".prx") || !strcasecmp(ext,".sprx"))) return 0755;
    return 0644;
}
static bool has_mode(const char *path,mode_t mode,bool directory) {
    struct stat s;
    return !lstat(path,&s) && (directory?S_ISDIR(s.st_mode):S_ISREG(s.st_mode)) &&
           (s.st_mode&07777)==mode;
}
// A store may apply its own modes. Require usable directories and launch
// permissions but never chmod, repair or remove anything in a store title.
static bool usable(const char *path,mode_t mode,bool directory,bool store) {
    if(!store) return has_mode(path,mode,directory);
    struct stat s;
    mode_t needed=mode&0500;
    return !lstat(path,&s) && (directory?S_ISDIR(s.st_mode):S_ISREG(s.st_mode)) &&
           (s.st_mode&needed)==needed;
}
static bool complete(const char *dir,bool store) {
    char path[CAP];
    if(!usable(dir,0755,true,store)) return false;
    for(int i=0;folders[i];i++)
        if(!join(path,dir,folders[i]) || !usable(path,0755,true,store)) return false;
    for(size_t i=0;i<nb_count;i++) {
        const Asset *a=&nb_assets[i];
        if(!join(path,dir,a->path) || !usable(path,asset_mode(a->path),false,store) ||
           !nb_matches(path,a->size,a->sha256)) return false;
    }
    return true;
}
static bool report_error(const char *reason);
static bool file_error(const char *action,const char *path,int code) {
    char message[384];
    snprintf(message,sizeof message,"%s failed for %.190s (%d, %.100s)",action,path,code,strerror(code));
    return report_error(message);
}
// A loader's umask may remove bits. Only adjust descriptors we just
// created. Existing installations are repaired via the normal staged swap.
static bool set_mode(int fd,mode_t mode) {
    struct stat s;
    if(fstat(fd,&s)) return false;
    if((s.st_mode&07777)==mode) return true;
    if(fchmod(fd,mode) || fstat(fd,&s)) return false;
    if((s.st_mode&07777)==mode) return true;
    errno=EACCES;
    return false;
}
static bool create_folder(const char *path) {
    if(mkdir(path,0755)) return file_error("Create",path,errno);
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if(fd<0) return file_error("Open directory",path,errno);
    int failure=set_mode(fd,0755)?0:errno;
    close(fd);
    return !failure || file_error("Set directory permissions",path,failure);
}
// Avoid a second in-memory copy of large title files in the payload process.
static bool extract(const Asset *a,const char *path) {
    if(a->offset>nb_app_size || a->packed>nb_app_size-a->offset || a->packed>UINT_MAX ||
       !a->size || a->size>64u*1024*1024) return report_error("Invalid embedded title table.");
    z_stream z={0};
    z.next_in=(Bytef *)(nb_app+a->offset);
    z.avail_in=(uInt)a->packed;
    if(inflateInit(&z)!=Z_OK) return report_error("Cannot initialize the Media decompressor.");
    mode_t mode=asset_mode(a->path);
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,mode);
    if(fd<0) {
        int cause=errno;
        inflateEnd(&z);
        return file_error("Create",a->path,cause);
    }
    static unsigned char chunk[32768];
    const char *action="Decompression";
    int failure=0;
    for(;;) {
        z.next_out=chunk;
        z.avail_out=sizeof chunk;
        int rc=inflate(&z,Z_NO_FLUSH);
        if((rc!=Z_OK && rc!=Z_STREAM_END) || z.total_out>a->size) {
            failure=rc==Z_MEM_ERROR?ENOMEM:EINVAL;
            break;
        }
        size_t used=sizeof chunk-z.avail_out;
        for(size_t i=0;i<used;) {
            ssize_t n=write(fd,chunk+i,used-i);
            if(n<0 && errno==EINTR) continue;
            if(n<=0) {failure=n<0?errno:EIO;action="Write";break;}
            i+=(size_t)n;
        }
        if(failure) break;
        if(rc==Z_STREAM_END) {
            if(z.avail_in || z.total_out!=a->size) failure=EINVAL;
            break;
        }
    }
    inflateEnd(&z);
    if(!failure && !set_mode(fd,mode)) {failure=errno;action="Set file permissions";}
    if(!failure && fsync(fd)) {failure=errno;action="Sync";}
    if(close(fd) && !failure) {failure=errno;action="Close";}
    if(failure) return file_error(action,a->path,failure);
    if(!nb_matches(path,a->size,a->sha256)) return file_error("SHA-256 verification",a->path,EIO);
    return true;
}
static bool unpack(void) {
    if(!create_folder(STAGE)) return false;
    if(!nb_write(STAGE "/" MARKER,nb_title,strlen(nb_title),0644))
        return file_error("Write",STAGE "/" MARKER,errno);
    char path[CAP];
    for(int i=0;folders[i];i++) {
        if(!join(path,STAGE,folders[i])) return report_error("Invalid title folder.");
        if(!create_folder(path)) return false;
    }
    for(size_t i=0;i<nb_count;i++) {
        const Asset *a=&nb_assets[i];
        if(!join(path,STAGE,a->path)) return report_error("Invalid embedded file path.");
        char step[224];
        snprintf(step,sizeof step,"Extracting and verifying %.175s",a->path);
        install_status(step);
        if(!extract(a,path)) return false;
    }
    for(int i=0;folders[i];i++) if(join(path,STAGE,folders[i])) nb_sync(path);
    nb_sync(STAGE);
    return true;
}
static bool move_title(const char *from,const char *to) {
    if(!nb_absent(to) || rename(from,to)) return false;
    nb_sync(ROOT);
    nb_sync(LIBRARY);
    return true;
}
void install_status(const char *state) {
    char text[512];
    snprintf(text,sizeof text,"netBlocker " NB_VERSION "  %s/%s\n%s\n",LIBRARY,nb_title,state);
    nb_status_file(ROOT "/install.log",text);
}
static bool report_error(const char *reason) {
    install_status(reason);
    fprintf(stderr,"netBlocker: %s\n",reason);
    return false;
}
bool install_app(void) {
    char dest[CAP];
    if(!nb_dir(ROOT) || !join(dest,LIBRARY,nb_title))
        return report_error("Cannot access the homebrew folder. Check permissions.");
    if(!nb_dir(LIBRARY) && !create_folder(LIBRARY)) return false;
    if(store_dashboard()) {
        char file[CAP],id[TITLE];
        size_t len=strlen(nb_title);
        if(!nb_dir(dest) || !join(file,dest,"assets") || !nb_dir(file) ||
           !join(file,dest,MARKER) || !nb_absent(file) ||
           !join(file,dest,STORE_FILE) || len>=sizeof id || !nb_read(file,id,len) ||
           memcmp(id,nb_title,len) || !complete(dest,true))
            return report_error("Store dashboard mismatch. Install the dashboard and ELF from the same release. Store files unchanged.");
        char info[384];
        snprintf(info,sizeof info,"Store dashboard verified. Update both files together.\n%s\n%s",nb_media_info,nb_store_digest);
        install_status(info);
        return true;
    }
    // Recover an interrupted swap before considering the current version.
    if(nb_absent(dest) && !nb_absent(BACKUP) &&
       (!managed(BACKUP) || !move_title(BACKUP,dest)))
        return report_error("Recovery blocked. Back up and inspect title.old.");
    bool exists=!nb_absent(dest);
    if(exists && !managed(dest))
        return report_error("Unrecognized title or extra files. Back up and inspect the title folder.");
    if(!clear_scratch(STAGE)) return report_error("Cannot clear title.new. Inspect its contents.");
    if(!exists || !complete(dest,false)) {
        if(!unpack()) return false;
        install_status("Moving the verified title into the homebrew folder.");
        if(!clear_scratch(BACKUP)) return report_error("Cannot clear title.old. Inspect its contents.");
        if(store_dashboard() || (exists && !managed(dest)) || (!exists && !nb_absent(dest)))
            return report_error("Dashboard changed during install. Stop the loader and check the title.");
        if(exists && !move_title(dest,BACKUP)) return report_error("Cannot move the installed title. Close the app and check permissions.");
        if(!move_title(STAGE,dest)) {
            int cause=errno;
            if(exists && !move_title(BACKUP,dest))
                return report_error("Title swap interrupted. Previous title retained in title.old.");
            return file_error("Move",dest,cause);
        }
    }
    char result[256];
    snprintf(result,sizeof result,"Media files verified, including launch permissions.\n%s\n"
             "Check the registered version for %s in ShadowMountPlus.",nb_media_info,nb_title);
    install_status(result);
    return true;
}
