/* Local per-chat drafts. Atomic replacement with backup: Win98-compatible APIs. */
static int draft_dirty, draft_loading, draft_warning;
static char draft_root[MAX_PATH];
static DWORD draft_serial;
static int replace_local_file(const char *temporary,const char *destination)
{
    char backup[MAX_PATH];
    int existed;
    if(lstrlenA(destination)>MAX_PATH-5) return 0;
    lstrcpyA(backup,destination); lstrcatA(backup,".bak");
    existed=GetFileAttributesA(destination)!=0xffffffffUL;
    if(existed) {
        DeleteFileA(backup);
        if(!MoveFileA(destination,backup)) return 0;
    }
    if(!MoveFileA(temporary,destination)) { if(existed) MoveFileA(backup,destination); return 0; }
    return 1;
}
static int draft_location(char *out,const char *ident,const char *suffix)
{
    char folder[MAX_PATH],*end;
    const char *p;
    if(!valid_id((const unsigned char *)ident)) return 0;
    for(p=server_ip;*p;p++) if((*p<'0' || *p>'9') && *p!='.') return 0;
    if(!server_ip[0]) return 0;
    lstrcpyA(folder,preferences); end=strrchr(folder,'\\'); if(!end) return 0; *end=0;
    if(lstrlenA(folder)>MAX_PATH-100) return 0;
    lstrcatA(folder,"\\drafts"); CreateDirectoryA(folder,NULL);
    lstrcatA(folder,"\\"); lstrcatA(folder,server_ip); CreateDirectoryA(folder,NULL);
    lstrcpyA(draft_root,folder); lstrcpyA(out,folder); lstrcatA(out,"\\"); lstrcatA(out,ident); lstrcatA(out,suffix);
    return 1;
}
#include "draft_format.h"
static int read_draft_file(const char *path,char *text,char *name,char *cache);
static int generated_cache(const char *base)
{
    const char *p;
    if(strlen(base)<39 || strncmp(base,active_id,32) || base[32]!='_') return 0;
    p=base+33;
    if(*p<'0' || *p>'9') return 0;
    while(*p>='0' && *p<='9') p++;
    if(*p++!='_' || *p<'0' || *p>'9') return 0;
    while(*p>='0' && *p<='9') p++;
    return !strcmp(p,".img");
}
static int own_cache_path(const char *path)
{
    int n=lstrlenA(draft_root);
    return n && !strncmp(path,draft_root,n) && path[n]=='\\' && generated_cache(path+n+1);
}
/* Only a rotated-out backup is collectible. Keep unreadable/recovery drafts. */
static void release_cache(const char *old)
{
    char path[MAX_PATH],cache[101],text[4096],name[MAX_PATH];
    const char *suffixes[]={".draft",".draft.bak",".draft.recovery",".draft.tmp"};
    int i;
    if(!generated_cache(old)) return;
    for(i=0;i<4;i++) {
        if(!draft_location(path,active_id,suffixes[i])) return;
        if(GetFileAttributesA(path)==0xffffffffUL) {
            if(GetLastError()==ERROR_FILE_NOT_FOUND) continue;
            return;
        }
        if(!read_draft_file(path,text,name,cache) || !strcmp(old,cache)) return;
    }
    if(draft_location(path,active_id,old+32)) DeleteFileA(path);
}
static int save_draft(HWND window)
{
    char path[MAX_PATH],temporary[MAX_PATH],cache[MAX_PATH],suffix[48],*base;
    static unsigned char data[4800];
    char text[4096];
    char old[101],old_name[MAX_PATH],old_text[4096];
    unsigned long n;
    HANDLE file;
    DWORD written;
    if(draft_loading || !active_id[0] || !draft_dirty) return 1;
    if(!draft_location(path,active_id,".draft")) goto failed;
    if(image_path[0] && !own_cache_path(image_path)) {
        wsprintfA(suffix,"_%lu_%lu.img",GetTickCount(),++draft_serial);
        if(!draft_location(cache,active_id,suffix) || !CopyFileA(image_path,cache,TRUE)) goto failed;
        lstrcpyA(image_path,cache);
    }
    GetWindowTextA(input_box,text,sizeof(text));
    base=strrchr(image_path,'\\'); base=base ? base+1:image_path;
    n=draft_encode(data,sizeof(data),text,image_name,base);
    if(!n) goto failed;
    lstrcpyA(temporary,path); lstrcatA(temporary,".tmp");
    file=CreateFileA(temporary,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) goto failed;
    if(!WriteFile(file,data,n,&written,NULL) || written!=n || !FlushFileBuffers(file)) { CloseHandle(file); goto failed; }
    CloseHandle(file);
    old[0]=0;
    if(draft_location(cache,active_id,".draft.bak") && !read_draft_file(cache,old_text,old_name,old)) old[0]=0;
    if(!replace_local_file(temporary,path)) goto failed;
    release_cache(old);
    draft_dirty=0; draft_warning=0; return 1;
failed:
    if(!draft_warning) { draft_warning=1; MessageBoxA(window,"Draft could not be saved. Keep this window open and check the folder permissions or free space.","RetroPrompt",MB_OK | MB_ICONERROR); }
    return 0;
}
static int read_draft_file(const char *path,char *text,char *name,char *cache)
{
    HANDLE file;
    static unsigned char data[4800];
    unsigned long n;
    DWORD got;
    file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) return 0;
    n=GetFileSize(file,NULL);
    if(n<20 || n>sizeof(data) || !ReadFile(file,data,n,&got,NULL) || got!=n) { CloseHandle(file); return 0; }
    CloseHandle(file);
    return draft_decode(data,n,text,name,cache);
}
static void restore_draft(HWND window)
{
    char path[MAX_PATH],backup[MAX_PATH],text[4096],name[MAX_PATH],cache[101],label[MAX_PATH+80];
    int existed;
    draft_loading=1; image_path[0]=image_name[0]=0;
    SetWindowTextA(input_box,""); SetWindowTextA(image_label,"Aucune image jointe");
    if(draft_location(path,active_id,".draft")) {
        existed=GetFileAttributesA(path)!=0xffffffffUL;
        lstrcpyA(backup,path); lstrcatA(backup,".bak");
        if(read_draft_file(path,text,name,cache) || read_draft_file(backup,text,name,cache)) {
            SetWindowTextA(input_box,text); SendMessageA(input_box,EM_EMPTYUNDOBUFFER,0,0);
            if(cache[0]) {
                lstrcpyA(image_path,draft_root); lstrcatA(image_path,"\\"); lstrcatA(image_path,cache); lstrcpyA(image_name,name);
                wsprintfA(label,"%s",name); SetWindowTextA(image_label,label);
                if(GetFileAttributesA(image_path)==0xffffffffUL) MessageBoxA(window,"The draft image is missing. Attach it again or remove it before sending.","RetroPrompt",MB_OK | MB_ICONWARNING);
            }
        } else if(existed) {
            char recovery[MAX_PATH];
            lstrcpyA(recovery,path); lstrcatA(recovery,".recovery");
            CopyFileA(path,recovery,TRUE);
            MessageBoxA(window,"The draft file is damaged. It has been kept for recovery.","RetroPrompt",MB_OK | MB_ICONWARNING);
        }
    }
    draft_dirty=0; draft_loading=0;
}
static void accepted_draft(HWND window)
{
    char cached[MAX_PATH];
    lstrcpyA(cached,image_path);
    draft_loading=1;
    SetWindowTextA(input_box,""); image_path[0]=image_name[0]=0; SetWindowTextA(image_label,"Aucune image jointe");
    draft_loading=0; draft_dirty=1;
    if(save_draft(window)) {
        char path[MAX_PATH];
        if(draft_location(path,active_id,".draft.bak")) DeleteFileA(path);
        if(own_cache_path(cached)) release_cache(strrchr(cached,'\\')+1);
    } else MessageBoxA(window,"Message accepted by the relay, but the local draft could not be cleared on disk. Do not send it again after restarting.","RetroPrompt",MB_OK | MB_ICONWARNING);
}
