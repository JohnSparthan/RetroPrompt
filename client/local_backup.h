/* Local archive v1, little endian DWORDs on Win32. Only INI and draft data. */
static int restored_client;
static int child_path(char *dst,const char *dir,const char *name)
{
    if(strlen(dir)+strlen(name)+2>MAX_PATH) return 0;
    wsprintfA(dst,"%s\\%s",dir,name); return 1;
}
static DWORD fingerprint(DWORD hash,const unsigned char *data,size_t size)
{
    while(size--) hash=(hash^*data++)*16777619UL;
    return hash;
}
static int stream_bytes(FILE *from,FILE *to,DWORD len,DWORD *hash)
{
    unsigned char buf[4096]; size_t n;
    while(len) {
        n=len>sizeof(buf) ? sizeof(buf):(size_t)len;
        if(fread(buf,1,n,from)!=n || fwrite(buf,1,n,to)!=n) return 0;
        *hash=fingerprint(*hash,buf,n); len-=n;
    }
    return 1;
}
static int write_entry(FILE *out,const char *root,const char *rel)
{
    char path[MAX_PATH]; DWORD n=(DWORD)strlen(rel),size,h=fingerprint(2166136261UL,(const unsigned char *)rel,n);
    FILE *f; long end; int ok;
    if(!child_path(path,root,rel) || !(f=fopen(path,"rb"))) return 0;
    ok=!fseek(f,0,SEEK_END) && (end=ftell(f))>=0 && !fseek(f,0,SEEK_SET);
    if(ok) {
        size=(DWORD)end;
        ok=fwrite(&n,4,1,out)==1 && fwrite(rel,1,n,out)==n && fwrite(&size,4,1,out)==1 &&
           stream_bytes(f,out,size,&h) && fwrite(&h,4,1,out)==1;
    }
    fclose(f); return ok;
}
static int draft_tree(FILE *out,const char *root,const char *rel,int level)
{
    WIN32_FIND_DATAA item; HANDLE scan;
    char dir[MAX_PATH],glob[MAX_PATH],next[MAX_PATH]; int ok=1;
    if(!child_path(dir,root,rel) || !child_path(glob,dir,"*")) return 0;
    scan=FindFirstFileA(glob,&item);
    if(scan==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND || GetLastError()==ERROR_PATH_NOT_FOUND;
    do {
        if(!strcmp(item.cFileName,".") || !strcmp(item.cFileName,"..")) continue;
        if((item.dwFileAttributes & 0x400) || !child_path(next,rel,item.cFileName)) ok=0;
        else if(item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok=level==0 && draft_tree(out,root,next,1);
        else ok=level==1 && write_entry(out,root,next);
    } while(ok && FindNextFileA(scan,&item));
    if(GetLastError()!=ERROR_NO_MORE_FILES) ok=0;
    FindClose(scan); return ok;
}
static int save_local_archive(const char *root,const char *path)
{
    FILE *f=fopen(path,"wb"); DWORD end=0; int ok;
    if(!f) return 0;
    ok=fwrite("RGBK1",1,5,f)==5 && write_entry(f,root,"retroprompt.ini") && draft_tree(f,root,"drafts",0) && fwrite(&end,4,1,f)==1;
    if(fclose(f)) ok=0;
    if(!ok) DeleteFileA(path);
    return ok;
}
static int make_dir(const char *path)
{
    return CreateDirectoryA(path,NULL) || GetLastError()==ERROR_ALREADY_EXISTS;
}
static int extract_local(const char *stage,const char *path)
{
    FILE *in=fopen(path,"rb"),*out;
    char magic[5],rel[MAX_PATH],dest[MAX_PATH],*leaf,*p,*sep;
    DWORD size,n,h,stored; int ini=0,ok=0;
    if(!in) return 0;
    if(fread(magic,1,5,in)!=5 || memcmp(magic,"RGBK1",5)) goto done;
    while(fread(&n,4,1,in)==1) {
        if(!n) { ok=ini && fgetc(in)==EOF && !ferror(in); break; }
        if(n>=MAX_PATH || fread(rel,1,n,in)!=n || fread(&size,4,1,in)!=1) break;
        rel[n]=0; if(strlen(rel)!=n || !child_path(dest,stage,rel)) break;
        h=fingerprint(2166136261UL,(const unsigned char *)rel,n);
        if(!strcmp(rel,"retroprompt.ini") || !strcmp(rel,"retrogpt.ini")) {
            if(ini || !child_path(dest,stage,"retroprompt.ini")) break;
            ini=1;
        }
        else {
            if(strncmp(rel,"drafts\\",7) || !(leaf=strchr(rel+7,'\\')) || leaf==rel+7) break;
            for(p=rel+7;p<leaf;p++) if(!strchr("0123456789.",*p)) goto done;
            if(rel[7]=='.' || leaf[-1]=='.') break;
            /* All generated filenames start with a 32-byte hexadecimal chat ID. */
            if(strlen(++leaf)<33 || !valid_id((unsigned char *)leaf)) break;
            for(p=leaf;*p;p++) if(!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-",*p)) goto done;
            if(p[-1]=='.') break;
            sep=strrchr(dest,'\\'); *sep=0; if(!make_dir(dest)) break; *sep='\\';
        }
        if(GetFileAttributesA(dest)!=0xffffffffUL || !(out=fopen(dest,"wb"))) break;
        ok=stream_bytes(in,out,size,&h);
        if(fclose(out)) ok=0;
        if(!ok || fread(&stored,4,1,in)!=1 || h!=stored) { ok=0; break; }
        ok=0;
    }
done:
    fclose(in); return ok;
}
static void local_snapshot(HWND window,int restore)
{
    char root[MAX_PATH],path[MAX_PATH]="",temp[MAX_PATH],stage[MAX_PATH],before[MAX_PATH],name[64],*sep;
    char draft[MAX_PATH],newdraft[MAX_PATH],newini[MAX_PATH],oldini[MAX_PATH],olddraft[MAX_PATH];
    OPENFILENAMEA ofn; int had,done_ini=0,done_draft=0,moved_new_ini=0;
    if(busy || running || !save_draft(window)) return;
    save_preferences(); WritePrivateProfileStringA(NULL,NULL,NULL,preferences);
    lstrcpyA(root,preferences); sep=strrchr(root,'\\'); if(!sep) return; *sep=0;
    ZeroMemory(&ofn,sizeof(ofn)); ofn.lStructSize=offsetof(OPENFILENAMEA,lpTemplateName)+sizeof(ofn.lpTemplateName);
    ofn.hwndOwner=window; ofn.lpstrFilter="RetroPrompt client (*.rgb)\0*.rgb\0\0"; ofn.lpstrDefExt="rgb";
    ofn.lpstrFile=path; ofn.nMaxFile=sizeof(path); ofn.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|(restore ? OFN_FILEMUSTEXIST:OFN_OVERWRITEPROMPT);
    if(!(restore ? GetOpenFileNameA(&ofn):GetSaveFileNameA(&ofn))) return;
    if(!restore) {
        if(strlen(path)<4 || lstrcmpiA(path+strlen(path)-4,".rgb") ||
           (strlen(path)>strlen(root)+8 && CompareStringA(LOCALE_USER_DEFAULT,NORM_IGNORECASE,root,strlen(root),path,strlen(root))==2 && CompareStringA(LOCALE_USER_DEFAULT,NORM_IGNORECASE,path+strlen(root),8,"\\drafts\\",8)==2)) goto failure;
        if(strlen(path)>MAX_PATH-6) goto failure;
        lstrcpyA(temp,path); lstrcatA(temp,".tmp");
        if(GetFileAttributesA(temp)!=0xffffffffUL || !save_local_archive(root,temp) || !replace_local_file(temp,path)) goto failure;
        MessageBoxA(window,"Sauvegarde du client terminee.","RetroPrompt",MB_OK); return;
    }
    if(MessageBoxA(window,"Restaurer preferences et brouillons puis fermer RetroPrompt ?","RetroPrompt",MB_YESNO|MB_DEFBUTTON2)!=IDYES) return;
    wsprintfA(name,"restore-%lu",GetTickCount());
    if(!child_path(stage,root,name) || !CreateDirectoryA(stage,NULL) || !child_path(newdraft,stage,"drafts") ||
       !CreateDirectoryA(newdraft,NULL) || !extract_local(stage,path) || !child_path(newini,stage,"retroprompt.ini")) goto failure;
    wsprintfA(name,"avant-%lu",GetTickCount());
    if(!child_path(before,root,name) || !CreateDirectoryA(before,NULL) || !child_path(oldini,before,"retroprompt.ini") ||
       !child_path(olddraft,before,"drafts") || !child_path(draft,root,"drafts")) goto failure;
    if(!child_path(temp,before,"client.rgb") || !save_local_archive(root,temp)) goto failure;
    had=GetFileAttributesA(draft)!=0xffffffffUL;
    if(!(done_ini=MoveFileA(preferences,oldini))) goto failure;
    if(had && !(done_draft=MoveFileA(draft,olddraft))) goto rollback;
    if(!(moved_new_ini=MoveFileA(newini,preferences)) || !MoveFileA(newdraft,draft)) goto rollback;
    restored_client=1;
    MessageBoxA(window,"Restauration terminee. Relance RetroPrompt.","RetroPrompt",MB_OK);
    DestroyWindow(window); return;
rollback:
    if(moved_new_ini) MoveFileA(preferences,newini);
    if(done_draft) MoveFileA(olddraft,draft);
    if(done_ini) MoveFileA(oldini,preferences);
failure:
    MessageBoxA(window,"Operation incomplete. Verifier le fichier et l'espace disque.","RetroPrompt",MB_OK|MB_ICONERROR);
}
