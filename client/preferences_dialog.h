/* Temporary preference values: Cancel discards only unapplied edits. */
typedef struct {
    int connect,reconnect,remember,ctrl,confirm,quota,language,speed;
    LOGFONTA fonts[3]; COLORREF normal[5]; int high; COLORREF colors[3],background,input_bg; int points[3];
} PreferenceValues;
static PreferenceValues pref_edit;
static HWND pref_window,pref_tabs,pref_controls[64];
static int pref_groups[64],pref_count,pref_done,pref_defaults_changed,pref_page;
static char pref_default_model[128],pref_default_language[3];
static int choose_background(HWND window,COLORREF *color)
{
    CHOOSECOLORA cc;
    static COLORREF custom[16];
    ZeroMemory(&cc,sizeof(cc)); cc.lStructSize=sizeof(cc); cc.hwndOwner=window;
    cc.rgbResult=*color; cc.lpCustColors=custom; cc.Flags=CC_RGBINIT | CC_FULLOPEN;
    if(!ChooseColorA(&cc)) return 0;
    *color=cc.rgbResult; return 1;
}
static void refresh_ui(HWND window)
{
    HMENU old;
    old=main_menu; main_menu=create_menu(); SetMenu(window,main_menu); DestroyMenu(old);
    SetWindowTextA(test_button,"Envoyer \340 RetroPrompt"); SetWindowTextA(stop_button,"Arr\352ter");
    SetWindowTextA(latest_button,"Revenir en Bas"); SetWindowTextA(prev_button,"Previous messages");
    SetWindowTextA(next_button,"Next messages"); SetWindowTextA(first_button,"First page");
    SetWindowTextA(attach_button,"Joindre une image..."); SetWindowTextA(GetDlgItem(window,ID_REMOVE),"Gerer les images");
    SetWindowTextA(instant_button,"Afficher immediatement");
    if(!image_path[0]) SetWindowTextA(image_label,"Aucune image jointe");
    pick_dirty=1; SetWindowTextA(effort_label,"Reasoning effort"); SetWindowTextA(model_box,"Modele");
    if(loaded) { show_snapshot(); SetWindowTextA(quota_box,quota_text); }
    SetWindowTextA(connection_box,connected ? "Connected":"Disconnected");
    change_font(window); layout(window); update_controls(); DrawMenuBar(window);
}
static HWND pref_control(int group,const char *kind,const char *text,DWORD style,int x,int y,int w,int h,int id)
{
    HWND child;
    child=control(pref_window,kind,text,style,x,y,w,h,id);
    pref_controls[pref_count]=child; pref_groups[pref_count++]=group;
    return child;
}
static void pref_show(int page)
{
    int i;
    pref_page=page;
    for(i=0;i<pref_count;i++) ShowWindow(pref_controls[i],pref_groups[i]==page ? SW_SHOW:SW_HIDE);
}
static int checked(int id) { return SendMessageA(GetDlgItem(pref_window,id),BM_GETCHECK,0,0)==BST_CHECKED; }
static void check(int id,int value) { SendMessageA(GetDlgItem(pref_window,id),BM_SETCHECK,value ? BST_CHECKED:BST_UNCHECKED,0); }
static void pref_read(void)
{
    pref_edit.confirm=checked(301); pref_edit.quota=checked(302);
    pref_edit.connect=checked(310); pref_edit.reconnect=checked(311); pref_edit.remember=checked(312);
    pref_edit.ctrl=checked(320);
    pref_edit.language=(int)SendMessageA(GetDlgItem(pref_window,340),CB_GETCURSEL,0,0);
    pref_edit.speed=(int)SendMessageA(GetDlgItem(pref_window,331),CB_GETCURSEL,0,0);
}
static void pref_apply(HWND parent)
{
    char model[128]; int lang;
    pref_read();
    GetWindowTextA(GetDlgItem(pref_window,343),browser_path,sizeof(browser_path));
    auto_connect=pref_edit.connect; auto_reconnect=pref_edit.reconnect; remember_access=pref_edit.remember;
    send_ctrl=pref_edit.ctrl; confirm_delete=pref_edit.confirm; quota_visible=pref_edit.quota;
    ui_language=pref_edit.language; english=ui_language!=0;
    animation_speed=pref_edit.speed==0 ? 0:10*(1<<pref_edit.speed);
    memcpy(role_fonts,pref_edit.fonts,sizeof(role_fonts)); memcpy(role_colors,pref_edit.colors,sizeof(role_colors)); memcpy(role_points,pref_edit.points,sizeof(role_points));
    chat_background=pref_edit.background; input_background=pref_edit.input_bg;
    { int selected=(int)SendMessageA(GetDlgItem(pref_window,337),CB_GETCURSEL,0,0);
      ui_points=selected==3 ? 12 : selected>0 ? selected+8:0; }
    WritePrivateProfileStructA("UI","NormalPalette",pref_edit.normal,sizeof(pref_edit.normal),preferences);
    WritePrivateProfileStringA("UI","HighContrast",pref_edit.high ? "1":"0",preferences);
    apply_interface_font(parent);
    if(loaded && connected) {
        selected_model(GetDlgItem(pref_window,303),model);
        lang=(int)SendMessageA(GetDlgItem(pref_window,341),CB_GETCURSEL,0,0);
        if(lang>=0 && lang<6 && model[0] && (strcmp(model,pref_default_model) || strcmp(language_codes[lang],pref_default_language))) {
            lstrcpyA(pref_default_model,model); lstrcpyA(pref_default_language,language_codes[lang]); pref_defaults_changed=1;
        }
    }
    save_preferences(); animate_step(1); if(loaded) present_snapshot(0); refresh_ui(parent);
}
static LRESULT CALLBACK pref_proc(HWND window,UINT message,WPARAM wp,LPARAM lp)
{
    int id,role; CHOOSEFONTA cf; HDC dc; int dpi;
    if(message==WM_NOTIFY && ((NMHDR *)lp)->idFrom==300 && ((NMHDR *)lp)->code==TCN_SELCHANGE) {
        pref_show((int)SendMessageA(pref_tabs,TCM_GETCURSEL,0,0)); return 0;
    }
    if(message==WM_COMMAND) {
        id=LOWORD(wp);
        if(id==IDOK || id==350) { pref_apply(GetParent(window)); if(id==IDOK) pref_done=1; return 0; }
        if(id==IDCANCEL) { pref_done=1; return 0; }
        if(id==344) {
            OPENFILENAMEA ofn;
            char path[MAX_PATH];
            ZeroMemory(&ofn,sizeof(ofn));
            GetWindowTextA(GetDlgItem(window,343),path,sizeof(path));
            ofn.lStructSize=offsetof(OPENFILENAMEA,lpTemplateName)+sizeof(ofn.lpTemplateName);
            ofn.hwndOwner=window; ofn.lpstrFile=path; ofn.nMaxFile=sizeof(path);
            ofn.lpstrFilter="Applications (*.exe)\0*.exe\0\0";
            ofn.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
            if(GetOpenFileNameA(&ofn)) SetWindowTextA(GetDlgItem(window,343),path);
            return 0;
        }
        if(id==342 && HIWORD(wp)==CBN_SELCHANGE) {
            pref_edit.points[2]=6+(int)SendMessageA((HWND)lp,CB_GETCURSEL,0,0); return 0;
        }
        if(id==321 || id==332 || id==333) {
            role=id==321 ? 2:id==332 ? 0:1;
            ZeroMemory(&cf,sizeof(cf)); dc=GetDC(window); dpi=GetDeviceCaps(dc,LOGPIXELSY); ReleaseDC(window,dc);
            pref_edit.fonts[role].lfHeight=-MulDiv(pref_edit.points[role],dpi,72);
            cf.lStructSize=sizeof(cf); cf.hwndOwner=window; cf.lpLogFont=&pref_edit.fonts[role];
            cf.Flags=CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_EFFECTS | CF_LIMITSIZE;
            cf.nSizeMin=6; cf.nSizeMax=role==2 ? 36:40; cf.rgbColors=pref_edit.colors[role];
            if(ChooseFontA(&cf)) { pref_edit.points[role]=cf.iPointSize/10; pref_edit.colors[role]=cf.rgbColors;
                if(role==2) SendMessageA(GetDlgItem(window,342),CB_SETCURSEL,pref_edit.points[2]-6,0);
            }
            return 0;
        }
        if(id==339) {
            if(pref_edit.high) {
                memcpy(pref_edit.colors,pref_edit.normal,sizeof(pref_edit.colors));
                pref_edit.background=pref_edit.normal[3]; pref_edit.input_bg=pref_edit.normal[4]; pref_edit.high=0;
            }
            return 0;
        }
        if(id==338) {
            if(!pref_edit.high) {
                memcpy(pref_edit.normal,pref_edit.colors,sizeof(pref_edit.colors));
                pref_edit.normal[3]=pref_edit.background; pref_edit.normal[4]=pref_edit.input_bg; pref_edit.high=1;
            }
            for(role=0;role<3;role++) pref_edit.colors[role]=RGB(255,255,255);
            pref_edit.background=pref_edit.input_bg=RGB(0,0,0);
            return 0;
        }
        if(id==336) { choose_background(window,&pref_edit.input_bg); return 0; }
        if(id==334) { choose_background(window,&pref_edit.background); return 0; }
        if(id==335) {
            pref_edit.high=0;
            for(role=0;role<3;role++) {
                ZeroMemory(&pref_edit.fonts[role],sizeof(LOGFONTA)); lstrcpyA(pref_edit.fonts[role].lfFaceName,"Arial");
                pref_edit.fonts[role].lfWeight=FW_NORMAL; pref_edit.fonts[role].lfCharSet=ANSI_CHARSET; pref_edit.points[role]=10; pref_edit.colors[role]=role==0 ? RGB(20,65,130):RGB(0,0,0);
            }
            SendMessageA(GetDlgItem(window,342),CB_SETCURSEL,4,0);
            pref_edit.input_bg=pref_edit.background=RGB(255,255,255); SendMessageA(GetDlgItem(window,337),CB_SETCURSEL,0,0); return 0;
        }
    }
    if(message==WM_CLOSE) { pref_done=1; return 0; }
    return DefWindowProcA(window,message,wp,lp);
}
static void preferences_dialog(HWND parent)
{
    MSG msg; RECT rect; TCITEMA tab; int i,result; HWND child;
    static const char *tabs[]={"General","Connection","Input","Appearance","Languages","Accessibility"};
    pref_edit.high=GetPrivateProfileStructA("UI","NormalPalette",pref_edit.normal,sizeof(pref_edit.normal),preferences) && GetPrivateProfileIntA("UI","HighContrast",0,preferences);
    if(!pref_edit.high && !chat_background && !input_background && role_colors[2]==RGB(255,255,255)) {
        pref_edit.high=1; pref_edit.normal[0]=RGB(20,65,130);
        pref_edit.normal[1]=pref_edit.normal[2]=0; pref_edit.normal[3]=pref_edit.normal[4]=RGB(255,255,255);
    }
    pref_edit.connect=auto_connect; pref_edit.reconnect=auto_reconnect; pref_edit.remember=remember_access;
    pref_edit.ctrl=send_ctrl; pref_edit.confirm=confirm_delete; pref_edit.quota=quota_visible; pref_edit.language=ui_language;
    pref_edit.input_bg=input_background; pref_edit.background=chat_background; memcpy(pref_edit.fonts,role_fonts,sizeof(role_fonts)); memcpy(pref_edit.colors,role_colors,sizeof(role_colors)); memcpy(pref_edit.points,role_points,sizeof(role_points));
    lstrcpyA(pref_default_model,snapshot.default_model); lstrcpyA(pref_default_language,snapshot.default_language);
    pref_done=pref_count=pref_defaults_changed=0; modal=1; GetWindowRect(parent,&rect);
    pref_window=CreateWindowExA(WS_EX_DLGMODALFRAME,"RetroPromptPreferences",tr("Preferences"),WS_POPUP | WS_CAPTION | WS_SYSMENU,rect.left+20,rect.top+25,635,425,parent,NULL,app_instance,NULL);
    if(!pref_window) { modal=0; return; }
    pref_tabs=control(pref_window,"SysTabControl32","",WS_TABSTOP,10,10,614,315,300);
    ZeroMemory(&tab,sizeof(tab)); tab.mask=TCIF_TEXT;
    for(i=0;i<6;i++) { tab.pszText=(LPSTR)tr(tabs[i]); SendMessageA(pref_tabs,TCM_INSERTITEMA,i,(LPARAM)&tab); }
    pref_control(0,"BUTTON","Confirm before deleting a chat",BS_AUTOCHECKBOX | WS_TABSTOP,28,55,565,24,301);
    pref_control(0,"BUTTON","Show account quota",BS_AUTOCHECKBOX | WS_TABSTOP,28,88,565,24,302);
    pref_control(0,"STATIC","Default model for new chats (relay setting):",0,28,128,565,22,0);
    child=pref_control(0,"COMBOBOX","",CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,28,155,560,180,303);
    fill_models(child,snapshot.default_model);
    EnableWindow(child,loaded && connected);
    pref_control(0,"STATIC","Drafts are saved automatically on this PC, separately for each chat.",0,28,205,560,48,0);
    pref_control(1,"BUTTON","Connect automatically at startup",BS_AUTOCHECKBOX | WS_TABSTOP,28,55,565,24,310);
    pref_control(1,"BUTTON","Reconnect automatically after interruption",BS_AUTOCHECKBOX | WS_TABSTOP,28,90,565,24,311);
    pref_control(1,"BUTTON","Memoriser l'acces sur ce PC",BS_AUTOCHECKBOX | WS_TABSTOP,28,125,565,24,312);
    pref_control(1,"STATIC","Automatic connection requires saved access. Messages are never resent automatically. Address and access code: Settings > Connection.",0,28,170,560,80,0);
    pref_control(1,"STATIC","Browser executable (empty = Windows default)",0,28,246,560,22,0);
    child=pref_control(1,"EDIT",browser_path,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,28,273,410,25,343);
    SendMessageA(child,EM_SETLIMITTEXT,MAX_PATH-1,0);
    pref_control(1,"BUTTON","Browse...",WS_TABSTOP,448,273,142,25,344);
    pref_control(2,"BUTTON","Send with Ctrl+Enter (otherwise Enter)",BS_AUTOCHECKBOX | WS_TABSTOP,28,55,565,24,320);
    pref_control(2,"STATIC","Shift+Enter always inserts a new line.",0,28,95,565,24,0);
    pref_control(3,"BUTTON","Input font...",WS_TABSTOP,28,140,270,28,321);
    pref_control(3,"STATIC","Taille du texte de saisie",0,28,186,270,24,0);
    child=pref_control(3,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,310,182,155,170,342);
    for(i=6;i<=36;i++) {
        char size_label[12]; wsprintfA(size_label,"%d pt",i);
        SendMessageA(child,CB_ADDSTRING,0,(LPARAM)size_label);
    }
    SendMessageA(child,CB_SETCURSEL,pref_edit.points[2]-6,0);
    pref_control(3,"BUTTON","Input background",WS_TABSTOP,310,140,280,28,336);
    pref_control(5,"STATIC","Interface font size",0,28,55,270,22,0);
    child=pref_control(5,"COMBOBOX","",CBS_DROPDOWNLIST | WS_TABSTOP,310,52,280,110,337);
    SendMessageA(child,CB_ADDSTRING,0,(LPARAM)tr("System"));
    SendMessageA(child,CB_ADDSTRING,0,(LPARAM)"9 pt");
    SendMessageA(child,CB_ADDSTRING,0,(LPARAM)"10 pt");
    SendMessageA(child,CB_ADDSTRING,0,(LPARAM)"12 pt");
    SendMessageA(child,CB_SETCURSEL,ui_points==12 ? 3 : ui_points ? ui_points-8:0,0);
    pref_control(3,"BUTTON","Police de mes messages...",WS_TABSTOP,28,55,270,30,332);
    pref_control(3,"BUTTON","Police des reponses...",WS_TABSTOP,310,55,280,30,333);
    pref_control(3,"BUTTON","Background color...",WS_TABSTOP,28,95,270,30,334);
    pref_control(3,"BUTTON","Retablir les valeurs par defaut",WS_TABSTOP,310,95,280,30,335);
    pref_control(5,"BUTTON","Contraste normal",WS_TABSTOP,310,232,270,28,339);
    pref_control(5,"BUTTON","Contraste eleve",WS_TABSTOP,28,232,270,28,338);
    pref_control(5,"STATIC","Vitesse d'affichage",0,28,145,565,22,0);
    child=pref_control(5,"COMBOBOX","",CBS_DROPDOWNLIST | WS_TABSTOP,28,175,560,140,331);
    { const char *speeds[4]={"Instantane","Lent (20 car./s)","Normal (40 car./s)","Rapide (80 car./s)"};
      for(i=0;i<4;i++) SendMessageA(child,CB_ADDSTRING,0,(LPARAM)tr(speeds[i])); }
    SendMessageA(child,CB_SETCURSEL,animation_speed==0 ? 0:animation_speed==20 ? 1:animation_speed==40 ? 2:3,0);
    pref_control(4,"STATIC","Langue de l'interface",0,28,55,565,22,0);
    child=pref_control(4,"COMBOBOX","",CBS_DROPDOWNLIST | WS_TABSTOP,28,82,560,180,340);
    for(i=0;i<6;i++) SendMessageA(child,CB_ADDSTRING,0,(LPARAM)language_names[i]);
    SendMessageA(child,CB_SETCURSEL,ui_language,0);
    pref_control(4,"STATIC","Default reply language for new chats (relay setting):",0,28,125,565,22,0);
    child=pref_control(4,"COMBOBOX","",CBS_DROPDOWNLIST | WS_TABSTOP,28,155,560,180,341);
    for(i=0;i<6;i++) { SendMessageA(child,CB_ADDSTRING,0,(LPARAM)language_names[i]); if(!strcmp(language_codes[i],snapshot.default_language)) SendMessageA(child,CB_SETCURSEL,i,0); }
    EnableWindow(child,loaded && connected);
    pref_control(4,"STATIC","Changing language does not translate existing messages. Font and file dialogs use the Windows system language.",0,28,205,560,60,0);
    check(301,confirm_delete); check(302,quota_visible); check(310,auto_connect); check(311,auto_reconnect); check(312,remember_access); check(320,send_ctrl);
    control(pref_window,"BUTTON","OK",WS_TABSTOP | BS_DEFPUSHBUTTON,260,343,110,28,IDOK);
    control(pref_window,"BUTTON","Annuler",WS_TABSTOP,380,343,110,28,IDCANCEL);
    control(pref_window,"BUTTON","Apply",WS_TABSTOP,500,343,110,28,350);
    fit_dialog(pref_window); pref_show(0); EnableWindow(parent,FALSE); ShowWindow(pref_window,SW_SHOW); SetFocus(pref_tabs);
    result=1;
    while(!pref_done && (result=GetMessageA(&msg,NULL,0,0))>0) if(!dialog_key(pref_window,&msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    DestroyWindow(pref_window); EnableWindow(parent,TRUE); SetActiveWindow(parent); modal=0;
    if(result<=0) { PostQuitMessage(result==0 ? (int)msg.wParam:1); return; }
    if(pref_defaults_changed) { wsprintfA(setting_value,"%s\n%s",pref_default_model,pref_default_language); start_request(parent,'F'); }
}
static void about_dialog(HWND parent)
{
    HWND window,icon; MSG msg; RECT rect; int result;
    dialog_done=0; modal=1; GetWindowRect(parent,&rect);
    window=CreateWindowExA(WS_EX_DLGMODALFRAME,"RetroPromptDialog",tr("About RetroPrompt"),WS_POPUP | WS_CAPTION | WS_SYSMENU,rect.left+35,rect.top+50,560,305,parent,NULL,app_instance,NULL);
    if(!window) { modal=0; return; }
    icon=control(window,"STATIC","",SS_ICON,20,25,48,48,0);
    SendMessageA(icon,STM_SETICON,(WPARAM)LoadImageA(app_instance,MAKEINTRESOURCEA(1),IMAGE_ICON,48,48,LR_DEFAULTCOLOR),0);
    control(window,"STATIC","RetroPrompt 1.0\r\nWindows 98 SE / Windows 11 - Codex\r\nLAN TCP/IP (TLS 1.2)\r\nGPL-3.0-only",0,90,25,435,75,0);
    control(window,"STATIC","Icon by JohnSparthan",0,90,100,435,22,0);
    control(window,"STATIC","Client natif GCC/MinGW. Brouillons sur le PC Windows 98.\r\nConversations et images sur le relais Windows 11 (SQLite).\r\nConnexion via Codex CLI (Apache 2.0). TLS 1.2.",0,90,125,435,68,0);
    control(window,"BUTTON","OK",WS_TABSTOP | BS_DEFPUSHBUTTON,215,213,110,28,IDCANCEL);
    EnableWindow(parent,FALSE); ShowWindow(window,SW_SHOW); result=1;
    while(!dialog_done && (result=GetMessageA(&msg,NULL,0,0))>0) if(!dialog_key(window,&msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    DestroyWindow(window); EnableWindow(parent,TRUE); SetActiveWindow(parent); modal=0;
    if(result<=0) PostQuitMessage(result==0 ? (int)msg.wParam:1);
}
