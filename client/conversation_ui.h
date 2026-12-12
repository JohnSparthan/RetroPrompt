/* The relay counts matches across pages. RichEdit resolves the actual range
   in its own coordinate system after the page has been rendered. */
static void occurrence_request(HWND main,int index)
{
    find_offset=index;
    wsprintfA(find_scope,"hits:%s",search_chat);
    start_request(main,'W');
}
static void close_search(void)
{
    HWND w=search_window;
    search_window=NULL;
    if(w) DestroyWindow(w);
}
static LRESULT CALLBACK search_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    int id=LOWORD(wp);
    if(msg==WM_CLOSE || (msg==WM_COMMAND && id==IDCANCEL)) {
        close_search(); return 0;
    }
    if(msg==WM_COMMAND && !busy) {
        if(id==1 && find_offset>0) occurrence_request(GetParent(w),find_offset-1);
        if(id==3 && find_offset+1<hit_total) occurrence_request(GetParent(w),find_offset+1);
        if(id==4) {
            HWND owner=GetParent(w); close_search(); PostMessageA(owner,WM_COMMAND,ID_FIND,0);
        }
        return 0;
    }
    return DefWindowProcA(w,msg,wp,lp);
}
static void open_search(HWND main,const char *chat)
{
    RECT r;
    close_search(); lstrcpyA(search_chat,chat); hit_total=0;
    GetWindowRect(main,&r);
    search_window=CreateWindowExA(WS_EX_TOOLWINDOW,"RetroPromptSearch",tr("Rechercher"),
        WS_POPUP|WS_CAPTION|WS_SYSMENU,r.left+16,r.bottom-145,515,115,main,NULL,app_instance,NULL);
    if(!search_window) return;
    control(search_window,"STATIC","",0,10,5,486,23,5);
    control(search_window,"BUTTON","Previous occurrence",WS_TABSTOP,10,33,105,30,1);
    control(search_window,"BUTTON","Next occurrence",WS_TABSTOP,120,33,105,30,3);
    control(search_window,"BUTTON","Rechercher...",WS_TABSTOP,230,33,142,30,4);
    control(search_window,"BUTTON","OK",WS_TABSTOP,380,33,106,30,IDCANCEL);
    fit_dialog(search_window); ShowWindow(search_window,SW_SHOW);
    occurrence_request(main,0);
}
static void show_occurrence(void)
{
    struct { CHARRANGE chrg; LPCSTR lpstrText; CHARRANGE chrgText; } f;
    char label[200];
    int i,found=0;
    if(!search_window || strcmp(active_id,search_chat)) return;
    ZeroMemory(&f,sizeof(f)); f.chrg.cpMax=-1; f.lpstrText=find_query;
    animate_step(1);
    for(i=0;hit_total && i<=hit_local;i++) {
        found=SendMessageA(output_box,EM_FINDTEXTEX,FR_DOWN,(LPARAM)&f)>=0;
        if(!found || f.chrgText.cpMax<=f.chrg.cpMin) { found=0; break; }
        f.chrg.cpMin=f.chrgText.cpMax;
    }
    if(found) {
        SendMessageA(output_box,EM_EXSETSEL,0,(LPARAM)&f.chrgText);
        SendMessageA(output_box,EM_HIDESELECTION,FALSE,0);
        SendMessageA(output_box,EM_SCROLLCARET,0,0);
    }
    wsprintfA(label,"%s  (%d/%d)",find_query,found ? find_offset+1:0,hit_total);
    SetWindowTextA(GetDlgItem(search_window,5),label);
    EnableWindow(GetDlgItem(search_window,1),find_offset>0);
    EnableWindow(GetDlgItem(search_window,3),find_offset+1<hit_total);
}
static void read_occurrence(HWND main)
{
    unsigned long page;
    if(!search_window) return;
    if(sscanf(result_data,"%d %lu %d",&hit_total,&page,&hit_local)!=3 || hit_local<0 || hit_local>30000 || hit_total<0) {
        close_search(); return;
    }
    wsprintfA(open_result,"%s\n%lu",search_chat,page);
    follow_latest=0; start_request(main,'o');
}
static void save_asset(HWND main,const char *key,const char *name)
{
    OPENFILENAMEA ofn;
    char path[MAX_PATH],*end;
    const char *suffix=!strcmp(key,"zip") ? ".zip":".png";
    int ok;
    ZeroMemory(&ofn,sizeof(ofn));
    lstrcpynA(path,name,MAX_PATH);
    ofn.lStructSize=offsetof(OPENFILENAMEA,lpTemplateName)+sizeof(ofn.lpTemplateName);
    ofn.hwndOwner=main; ofn.lpstrFile=path; ofn.nMaxFile=sizeof(path);
    ofn.lpstrFilter=!strcmp(key,"zip") ? "ZIP (*.zip)\0*.zip\0\0":"PNG (*.png)\0*.png\0\0";
    ofn.lpstrDefExt=suffix+1; ofn.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
    modal=1; ok=GetSaveFileNameA(&ofn); modal=0;
    if(!ok) return;
    end=strrchr(path,'.');
    if(!end || lstrcmpiA(end,suffix)) { MessageBoxA(main,suffix,"Extension",MB_OK); return; }
    lstrcpyA(export_path,path); lstrcpyA(asset_key,key); start_request(main,'E');
}
static void link_menu(HWND main,ENLINK *notification)
{
    TEXTRANGEA range;
    char url[2049];
    HMENU menu; POINT pt; int choice;
    char arguments[2052];
    LONG opened;
    range.chrg=notification->chrg;
    if(range.chrg.cpMin<0 || range.chrg.cpMax<=range.chrg.cpMin || range.chrg.cpMax-range.chrg.cpMin>2048) return;
    range.lpstrText=url;
    if(SendMessageA(output_box,EM_GETTEXTRANGE,0,(LPARAM)&range)<=0) return;
    if(!(strlen(url)>=7 && CompareStringA(LOCALE_USER_DEFAULT,NORM_IGNORECASE,url,7,"http://",7)==CSTR_EQUAL) &&
       !(strlen(url)>=8 && CompareStringA(LOCALE_USER_DEFAULT,NORM_IGNORECASE,url,8,"https://",8)==CSTR_EQUAL)) return;
    menu=CreatePopupMenu(); AppendMenuA(menu,MF_STRING,1,"Ouvrir le lien"); AppendMenuA(menu,MF_STRING,2,"Copy");
    GetCursorPos(&pt); choice=TrackPopupMenu(menu,TPM_RETURNCMD,pt.x,pt.y,0,main,NULL); DestroyMenu(menu);
    if(choice==1) {
        if(browser_path[0]) {
            if(strchr(url,'"') || strchr(url,'\r') || strchr(url,'\n')) return;
            wsprintfA(arguments,"\"%s\"",url);
            opened=(LONG)ShellExecuteA(main,"open",browser_path,arguments,NULL,SW_SHOWNORMAL);
        } else opened=(LONG)ShellExecuteA(main,"open",url,NULL,NULL,SW_SHOWNORMAL);
        if(opened<=32) MessageBoxA(main,"Browser unavailable. Check Preferences > Connection > Browser executable.","RetroPrompt",MB_OK|MB_ICONINFORMATION);
    }
    if(choice==2) {
        SendMessageA(output_box,EM_EXSETSEL,0,(LPARAM)&range.chrg); SendMessageA(output_box,WM_COPY,0,0);
    }
}
