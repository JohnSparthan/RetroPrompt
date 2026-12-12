static int choice_done,choice_result;
static LRESULT CALLBACK copy_dialog_proc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    if(message==WM_COMMAND && (LOWORD(wp)==IDOK || LOWORD(wp)==2)) { choice_result=LOWORD(wp); choice_done=1; return 0; }
    if(message==WM_CLOSE) { choice_done=1; return 0; }
    return DefWindowProcA(window,message,wp,lp);
}
static int copied_dialog(HWND parent)
{
    HWND dialog;
    RECT r;
    MSG msg;
    int result;
    GetWindowRect(parent,&r); choice_done=choice_result=0; modal=1;
    dialog=CreateWindowExA(WS_EX_DLGMODALFRAME,"RetroPromptCopy",tr("Copier"),WS_POPUP | WS_CAPTION | WS_SYSMENU,r.left+40,r.top+60,480,150,parent,NULL,app_instance,NULL);
    if(!dialog) { modal=0; return IDOK; }
    control(dialog,"STATIC","Derniere reponse copiee dans le presse-papiers.",0,12,15,450,40,0);
    control(dialog,"BUTTON","OK",WS_TABSTOP | BS_DEFPUSHBUTTON,170,70,90,28,IDOK);
    control(dialog,"BUTTON","Enregistrer sous...",WS_TABSTOP,270,70,180,28,2);
    EnableWindow(parent,FALSE); ShowWindow(dialog,SW_SHOW); SetFocus(GetDlgItem(dialog,IDOK)); result=1;
    while(!choice_done && (result=GetMessageA(&msg,NULL,0,0))>0)
        if(!dialog_key(dialog,&msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    EnableWindow(parent,TRUE); DestroyWindow(dialog); SetActiveWindow(parent); modal=0;
    if(result<=0) PostQuitMessage(result==0 ? (int)msg.wParam:1);
    return choice_result;
}
static int choose_save(HWND window,const char *title)
{
    OPENFILENAMEA ofn;
    char path[MAX_PATH];
    int was_modal, accepted;
    ZeroMemory(&ofn,sizeof(ofn)); lstrcpyA(path,"RetroPrompt.txt");
    ofn.lStructSize=(DWORD)(offsetof(OPENFILENAMEA,lpTemplateName)+sizeof(ofn.lpTemplateName));
    ofn.hwndOwner=window; ofn.lpstrFilter="Texte / Text (*.txt)\0*.txt\0Rich Text (*.rtf)\0*.rtf\0\0";
    ofn.lpstrFile=path; ofn.nMaxFile=sizeof(path); ofn.lpstrDefExt="txt"; ofn.lpstrTitle=tr(title);
    ofn.nFilterIndex=1; ofn.Flags=OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    was_modal=modal; modal=1; accepted=GetSaveFileNameA(&ofn); modal=was_modal;
    if(!accepted) return 0;
    export_rtf=ofn.nFilterIndex==2;
    /* The selected format is authoritative, including when the typed suffix differs. */
    {
        char *dot,*slash;
        dot=strrchr(path,'.'); slash=strrchr(path,'\\');
        if(dot && (!slash || dot>slash)) *dot=0;
        if(lstrlenA(path)>MAX_PATH-5) return 0;
        lstrcatA(path,export_rtf ? ".rtf" : ".txt");
        if(GetFileAttributesA(path)!=0xffffffffUL && MessageBoxA(window,english ? "Replace this file?":"Remplacer ce fichier ?",path,MB_YESNO | MB_DEFBUTTON2)!=IDYES) return 0;
    }
    lstrcpyA(export_path,path); return 1;
}
static void save_selection(HWND window)
{
    CHARRANGE range;
    EDITSTREAM stream;
    HANDLE file;
    DWORD written;
    SendMessageA(output_box,EM_EXGETSEL,0,(LPARAM)&range);
    if(range.cpMin==range.cpMax || !choose_save(window,"Enregistrer la selection")) return;
    piece_size=0; ZeroMemory(&stream,sizeof(stream)); stream.pfnCallback=stream_write;
    SendMessageA(output_box,EM_STREAMOUT,(export_rtf ? SF_RTF:SF_TEXT) | SFF_SELECTION,(LPARAM)&stream);
    if(stream.dwError) goto failed;
    file=CreateFileA(export_path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) goto failed;
    if(!WriteFile(file,piece_rtf,piece_size,&written,NULL) || written!=piece_size) { CloseHandle(file); goto failed; }
    if(!FlushFileBuffers(file)) { CloseHandle(file); goto failed; }
    CloseHandle(file); return;
failed:
    MessageBoxA(window,english ? "Could not save the selection.":"Impossible d'enregistrer la selection.","RetroPrompt",MB_OK | MB_ICONERROR);
}
static int clipboard_file(HWND window)
{
    HANDLE file;
    DWORD size,got;
    HGLOBAL memory;
    char *text;
    file=CreateFileA(export_path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) return 0;
    size=GetFileSize(file,NULL);
    if(size>32UL*1024UL*1024UL) { CloseHandle(file); return 0; }
    memory=GlobalAlloc(GMEM_MOVEABLE,size+1);
    if(!memory) { CloseHandle(file); return 0; }
    text=(char *)GlobalLock(memory);
    if(!text) { GlobalFree(memory); CloseHandle(file); return 0; }
    if(!ReadFile(file,text,size,&got,NULL) || got!=size) { GlobalUnlock(memory); GlobalFree(memory); CloseHandle(file); return 0; }
    text[size]=0; GlobalUnlock(memory); CloseHandle(file);
    if(!OpenClipboard(window)) { GlobalFree(memory); return 0; }
    if(!EmptyClipboard() || !SetClipboardData(CF_TEXT,memory)) { CloseClipboard(); GlobalFree(memory); return 0; }
    CloseClipboard(); DeleteFileA(export_path); return 1;
}
#include "image_set.h"
static void attach_image(HWND window)
{
    OPENFILENAMEA ofn;
    char path[MAX_PATH];
    ImagePart items[IMAGE_LIMIT];
    int count;
    HANDLE file;
    DWORD size;
    if(busy || running) return;
    if(!snapshot.vision) { MessageBoxA(window,english ? "Select a model that supports images.":"Selectionne un modele acceptant les images.","RetroPrompt",MB_OK); return; }
    ZeroMemory(&ofn,sizeof(ofn)); path[0]=0;
    ofn.lStructSize=(DWORD)(offsetof(OPENFILENAMEA,lpTemplateName)+sizeof(ofn.lpTemplateName));
    ofn.hwndOwner=window; ofn.lpstrFilter="Images BMP/JPEG/PNG\0*.bmp;*.jpg;*.jpeg;*.png\0\0";
    ofn.lpstrFile=path; ofn.nMaxFile=sizeof(path); ofn.Flags=OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if(!GetOpenFileNameA(&ofn)) return;
    file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) return;
    size=GetFileSize(file,NULL); CloseHandle(file);
    if(!size || size>8UL*1024UL*1024UL) { MessageBoxA(window,"Image : maximum 8 Mo / 8 MB.","RetroPrompt",MB_OK); return; }
    count=load_images(items);
    if(count<0 || count>=IMAGE_LIMIT) {
        MessageBoxA(window,"Quatre images maximum. Verifier les images deja jointes.","RetroPrompt",MB_OK); return;
    }
    {
        int i;
        for(i=0;i<count;i++) if(items[i].size==size && identical_image(&items[i],path)) {
            MessageBoxA(window,"Cette image est deja jointe.","RetroPrompt",MB_OK); return;
        }
    }
    lstrcpyA(items[count].path,path); GetFileTitleA(path,items[count].name,MAX_PATH);
    items[count].size=size; items[count].start=0;
    if(!write_images(items,count+1)) MessageBoxA(window,"Ajout impossible (8 Mo au total).","RetroPrompt",MB_OK);

}
static LRESULT CALLBACK output_proc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    HMENU menu;
    POINT point;
    CHARRANGE range;
    int command;
    LRESULT result;
    if(message==WM_CONTEXTMENU) {
        SendMessageA(window,EM_EXGETSEL,0,(LPARAM)&range);
        point.x=(short)LOWORD(lp); point.y=(short)HIWORD(lp);
        if(point.x==-1 && point.y==-1) { point.x=20; point.y=20; ClientToScreen(window,&point); }
        menu=CreatePopupMenu();
        AppendMenuA(menu,MF_STRING | (range.cpMin==range.cpMax ? MF_GRAYED:0),ID_SELCOPY,"Copier");
        AppendMenuA(menu,MF_STRING,ID_SELECTALL,"Tout selectionner");
        AppendMenuA(menu,MF_SEPARATOR,0,NULL);
        AppendMenuA(menu,MF_STRING | (range.cpMin==range.cpMax ? MF_GRAYED:0),ID_SELECTION,"Enregistrer la selection sous...");
        AppendMenuA(menu,MF_STRING | (range.cpMin==range.cpMax ? MF_GRAYED:0),ID_TRANSLATE_SEL,"Traduire la selection...");
        AppendMenuA(menu,MF_STRING,ID_TRANSLATE,"Traduire la conversation...");
        command=(int)TrackPopupMenu(menu,TPM_RETURNCMD | TPM_RIGHTBUTTON,point.x,point.y,0,GetParent(window),NULL);
        DestroyMenu(menu);
        if(command==ID_SELCOPY) SendMessageA(window,WM_COPY,0,0);
        if(command==ID_SELECTALL) { range.cpMin=0; range.cpMax=-1; SendMessageA(window,EM_EXSETSEL,0,(LPARAM)&range); }
        if(command==ID_TRANSLATE_SEL || command==ID_TRANSLATE) PostMessageA(GetParent(window),WM_COMMAND,command,0);
        if(command==ID_SELECTION) save_selection(GetParent(window));
        return 0;
    }
    result=CallWindowProcA(old_output_proc,window,message,wp,lp);
    if(!internal_scroll && (message==WM_VSCROLL || message==0x020a || message==WM_KEYUP || message==WM_LBUTTONUP)) {
        SendMessageA(window,EM_EXGETSEL,0,(LPARAM)&range);
        follow_latest=at_bottom() && range.cpMin==range.cpMax;
    }
    return result;
}
static void choose_style(HWND window,int role)
{
    CHOOSEFONTA choice;
    HDC dc;
    int dpi,accepted;
    if(busy) return;
    ZeroMemory(&choice,sizeof(choice)); dc=GetDC(window); dpi=GetDeviceCaps(dc,LOGPIXELSY); ReleaseDC(window,dc);
    role_fonts[role].lfHeight=-MulDiv(role_points[role],dpi,72);
    choice.lStructSize=sizeof(choice); choice.hwndOwner=window; choice.lpLogFont=&role_fonts[role];
    choice.Flags=CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_EFFECTS | CF_LIMITSIZE;
    choice.nSizeMin=6; choice.nSizeMax=role==2 ? 36:40; choice.rgbColors=role_colors[role];
    modal=1; accepted=ChooseFontA(&choice); modal=0;
    if(!accepted) return;
    role_points[role]=choice.iPointSize/10; role_colors[role]=choice.rgbColors; save_preferences();
    if(loaded) { animate_step(1); present_snapshot(0); }
}

static WNDPROC old_input_proc;
static LRESULT CALLBACK input_proc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    HMENU menu;
    POINT point;
    DWORD begin,end;
    int command;
    if(message!=WM_CONTEXTMENU) return CallWindowProcA(old_input_proc,window,message,wp,lp);
    SendMessageA(window,EM_GETSEL,(WPARAM)&begin,(LPARAM)&end);
    point.x=(short)LOWORD(lp); point.y=(short)HIWORD(lp);
    if(point.x==-1 && point.y==-1) { point.x=20; point.y=20; ClientToScreen(window,&point); }
    menu=CreatePopupMenu();
    AppendMenuA(menu,MF_STRING | (begin==end ? MF_GRAYED:0),ID_CUT,"Couper");
    AppendMenuA(menu,MF_STRING | (begin==end ? MF_GRAYED:0),ID_SELCOPY,"Copier");
    AppendMenuA(menu,MF_STRING | (IsClipboardFormatAvailable(CF_TEXT) ? 0:MF_GRAYED),ID_PASTE,"Coller");
    AppendMenuA(menu,MF_STRING,ID_SELECTALL,"Tout selectionner");
    command=(int)TrackPopupMenu(menu,TPM_RETURNCMD | TPM_RIGHTBUTTON,point.x,point.y,0,GetParent(window),NULL); DestroyMenu(menu);
    if(command==ID_CUT) SendMessageA(window,WM_CUT,0,0);
    if(command==ID_SELCOPY) SendMessageA(window,WM_COPY,0,0);
    if(command==ID_PASTE) SendMessageA(window,WM_PASTE,0,0);
    if(command==ID_SELECTALL) SendMessageA(window,EM_SETSEL,0,-1);
    return 0;
}
