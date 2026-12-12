/* Each local draft owns a single file, including ordered multi-image drafts.
   The bundle has a signature followed by little-endian lengths, names and pixels. */
#define IMAGE_LIMIT 4
#define IMAGE_BYTES (8UL*1024*1024)
typedef struct {
    char path[MAX_PATH],name[MAX_PATH];
    DWORD start,size;
} ImagePart;

static int identical_image(const ImagePart *part,const char *path)
{
    FILE *a=fopen(part->path,"rb"),*b=fopen(path,"rb");
    char x[2048],y[2048];
    DWORD left=part->size;
    int equal=a && b && fseek(a,(long)part->start,SEEK_SET)==0;
    while(equal && left) {
        size_t n=left>sizeof(x) ? sizeof(x):(size_t)left;
        equal=fread(x,1,n,a)==n && fread(y,1,n,b)==n && memcmp(x,y,n)==0;
        left-=n;
    }
    if(a) fclose(a);
    if(b) fclose(b);
    return equal;
}
static int load_images(ImagePart parts[IMAGE_LIMIT])
{
    HANDLE f;
    DWORD length,got,pos,sizes[2];
    int count=0;
    char tag[4];
    if(!image_path[0]) return 0;
    f=CreateFileA(image_path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE) return -1;
    length=GetFileSize(f,NULL);
    if(length && length<=IMAGE_BYTES && ReadFile(f,tag,4,&got,NULL)) {
        if(got!=4 || memcmp(tag,"RGI3",4)) {
            lstrcpyA(parts[0].name,image_name); lstrcpyA(parts[0].path,image_path);
            parts[0].size=length; parts[0].start=0; count=1;
        } else {
            pos=4;
            while(pos<length && count<IMAGE_LIMIT) {
                if(!ReadFile(f,sizes,8,&got,NULL) || got!=8) break;
                pos+=8;
                if(pos>length || !sizes[0] || sizes[0]>=MAX_PATH || sizes[0]>length-pos) break;
                if(!ReadFile(f,parts[count].name,sizes[0],&got,NULL) || got!=sizes[0]) break;
                pos+=sizes[0]; parts[count].name[got]=0;
                if(!sizes[1] || sizes[1]>length-pos) break;
                lstrcpyA(parts[count].path,image_path);
                parts[count].size=sizes[1]; parts[count].start=pos; pos+=sizes[1];
                if(SetFilePointer(f,pos,NULL,FILE_BEGIN)!=pos) break;
                count++;
            }
            if(pos!=length || !count || parts[count-1].start+parts[count-1].size!=length) count=0;
        }
    }
    CloseHandle(f);
    return count ? count:-1;
}

static int write_images(const ImagePart *parts,int count)
{
    char path[MAX_PATH],suffix[48],buffer[8192];
    HANDLE out,in;
    DWORD sizes[2],left,got,written,chunk,total=4;
    int i,ok;
    if(!count) {
        image_name[0]=image_path[0]=0;
        SetWindowTextA(image_label,"Aucune image jointe"); return 1;
    }
    for(i=0;i<count;i++) total+=8+lstrlenA(parts[i].name)+parts[i].size;
    if(total>IMAGE_BYTES) return 0;
    wsprintfA(suffix,"_%lu_%lu.img",GetTickCount(),++draft_serial);
    if(!draft_location(path,active_id,suffix)) return 0;
    out=CreateFileA(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(out==INVALID_HANDLE_VALUE) return 0;
    ok=WriteFile(out,"RGI3",4,&written,NULL) && written==4;
    for(i=0;i<count && ok;i++) {
        sizes[0]=lstrlenA(parts[i].name); sizes[1]=parts[i].size;
        in=CreateFileA(parts[i].path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        if(in==INVALID_HANDLE_VALUE) { ok=0; break; }
        ok=SetFilePointer(in,parts[i].start,NULL,FILE_BEGIN)==parts[i].start &&
            WriteFile(out,sizes,8,&written,NULL) && written==8 &&
            WriteFile(out,parts[i].name,sizes[0],&written,NULL) && written==sizes[0];
        left=parts[i].size;
        while(left && ok) {
            chunk=left>sizeof(buffer) ? sizeof(buffer):left;
            ok=ReadFile(in,buffer,chunk,&got,NULL) && got==chunk &&
               WriteFile(out,buffer,got,&written,NULL) && written==got;
            left-=chunk;
        }
        CloseHandle(in);
    }
    if(!FlushFileBuffers(out)) ok=0;
    CloseHandle(out);
    if(!ok) { DeleteFileA(path); return 0; }
    lstrcpyA(image_path,path);
    if(count==1) lstrcpyA(image_name,parts[0].name);
    else wsprintfA(image_name,"%d images",count);
    SetWindowTextA(image_label,image_name);
    return 1;
}

static void manage_images(HWND window)
{
    HMENU menu,sub;
    POINT pt;
    ImagePart items[IMAGE_LIMIT],chosen;
    int n,i,command,index;
    if(busy || running || !image_path[0]) return;
    n=load_images(items);
    if(n<0) {
        if(MessageBoxA(window,"Image inaccessible. Retirer la piece jointe du brouillon ?","RetroPrompt",MB_YESNO)!=IDYES) return;
        write_images(items,0);
    } else {
        menu=CreatePopupMenu();
        for(i=0;i<n;i++) {
            sub=CreatePopupMenu();
            AppendMenuA(sub,MF_STRING,i+1,"Retirer");
            if(i) AppendMenuA(sub,MF_STRING,i+11,"Placer en premier");
            AppendMenuA(menu,MF_POPUP,(UINT)sub,items[i].name);
        }
        GetCursorPos(&pt); modal=1;
        command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,NULL);
        modal=0; DestroyMenu(menu);
        if(!command) return;
        if(command>10) {
            index=command-11; chosen=items[index];
            memmove(items+1,items,index*sizeof(ImagePart)); items[0]=chosen;
        } else {
            index=command-1; n--;
            memmove(items+index,items+index+1,(n-index)*sizeof(ImagePart));
        }
        if(!write_images(items,n)) { MessageBoxA(window,"Modification impossible.","RetroPrompt",MB_OK); return; }
    }
    draft_dirty=1; save_draft(window);
}
