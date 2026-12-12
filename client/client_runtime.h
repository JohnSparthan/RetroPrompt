/* UI preferences, RTF presentation and animation. Win32 ANSI / C89. */
#include <stdio.h>
#include "animation.h"
#define ID_UI_FR 170
#define ID_UI_EN 171
#define ID_CHAT_FR 172
#define ID_CHAT_EN 173
#define ID_STYLE_USER 174
#define ID_STYLE_AGENT 175
#define ID_STYLE_RESET 176
#define ID_SPEED0 180
#define ID_FORGET 185
#define ID_ATTACH 186
#define ID_REMOVE 187
#define ID_INSTANT 188
#define ID_SELECTION 189
#define ID_CUT 190
#define ID_PASTE 191
#define ID_SELECTALL 192
#define ID_SELCOPY 193
#define WM_UPLOAD_PROGRESS (WM_APP+2)
static int ui_language, auto_connect=1, auto_reconnect=1, send_ctrl, confirm_delete=1;
static COLORREF input_background=0xffffffUL;
static int ui_points;
static char browser_path[MAX_PATH];
static HFONT ui_font,ui_fonts[3];
static COLORREF chat_background=0xffffffUL, rendered_background=0xffffffffUL;
static int english, remember_access, animation_speed=40, animating, revealed, target_length;
static int internal_scroll;
static int clipboard_pending, export_rtf;
static char preferences[MAX_PATH], image_path[MAX_PATH], image_name[MAX_PATH], rename_id[33];
static HWND target_box, attach_button, image_label, instant_button;
static WNDPROC old_output_proc;
static LOGFONTA role_fonts[3];
static COLORREF role_colors[3];
static int role_points[3]={10,10,10};
static char target_rtf[200001], piece_rtf[200001];
static unsigned long piece_size;
#define ID_PREFS 210
#define ID_COPY_ALL 211
#define ID_FIRST 212
#define ID_UNDO 213
#define ID_REDO 214
#define ID_DIAG 215
#define ID_SAVE_REPLY 216
#define ID_BACKGROUND 217
#define ID_INPUT_STYLE 218
#define ID_LANGUAGE_ALL 219
#define ID_UI_BASE 230
#define ID_CHAT_BASE 240
#define ID_AUTOSTART 250
#define ID_GUIDE 251
static HWND first_button,connection_box;
static int connected, auth_failed, automatic_request, connection_requested;
static DWORD next_reconnect, last_contact;
static char last_diagnostic[29000],last_error_stamp[32],last_check_stamp[32];
static const char *language_codes[]={"fr","en","de","es","it","pt"};
static const char *language_names[]={"Fran\347ais","English","Deutsch","Espa\361ol","Italiano","Portugu\352s"};
#include "translations.h"
#include "quota_labels.h"
static void image_label_font(void)
{
    HFONT font=image_path[0] ? send_font:ui_font;
    SendMessageA(image_label,WM_SETFONT,(WPARAM)(font ? font:GetStockObject(DEFAULT_GUI_FONT)),TRUE);
}
static BOOL local_text(HWND w,LPCSTR text)
{
    char kind[32],old[1600];
    const char *value;
    if(w && w==image_label) image_label_font();
    GetClassNameA(w,kind,sizeof(kind));
    value=(w==input_box || !lstrcmpA(kind,"EDIT")) ? text : w==quota_box ? quota_label(tr(text)):tr(text);
    if(w!=input_box && lstrcmpA(kind,"EDIT") && value && lstrlenA(value)<(int)sizeof(old)) {
        GetWindowTextA(w,old,sizeof(old));
        if(!strcmp(old,value)) return TRUE;
    }
    return SetWindowTextA(w,value);
}
static int local_message(HWND w,LPCSTR text,LPCSTR title,UINT flags)
{
    int previous,result;
    previous=modal; modal=1; result=MessageBoxA(w,tr(text),tr(title),flags); modal=previous; return result;
}
static BOOL local_menu(HMENU m,UINT f,UINT id,LPCSTR text) { return AppendMenuA(m,f,id,tr(text)); }
#define SetWindowTextA local_text
#define MessageBoxA local_message
#define AppendMenuA local_menu

static void save_preferences(void)
{
    char number[40], section[20];
    int i;
    WritePrivateProfileStringA("UI","Browser",browser_path,preferences);
    WritePrivateProfileStringA("Connection","Address",server_ip,preferences);
    WritePrivateProfileStringA("Connection","Code",remember_access ? access_code : "",preferences);
    WritePrivateProfileStringA("UI","English",english ? "1" : "0",preferences);
    wsprintfA(number,"%d",ui_language); WritePrivateProfileStringA("UI","Language",number,preferences);
    WritePrivateProfileStringA("Connection","AutoConnect",auto_connect ? "1":"0",preferences);
    WritePrivateProfileStringA("Connection","AutoReconnect",auto_reconnect ? "1":"0",preferences);
    WritePrivateProfileStringA("UI","SendCtrl",send_ctrl ? "1":"0",preferences);
    WritePrivateProfileStringA("UI","ConfirmDelete",confirm_delete ? "1":"0",preferences);
    WritePrivateProfileStringA("UI","Quota",quota_visible ? "1":"0",preferences);
    wsprintfA(number,"%lu",input_background); WritePrivateProfileStringA("UI","InputBackground",number,preferences);
    wsprintfA(number,"%d",ui_points); WritePrivateProfileStringA("UI","InterfacePoints",number,preferences);
    wsprintfA(number,"%lu",chat_background); WritePrivateProfileStringA("UI","Background",number,preferences);
    wsprintfA(number,"%d",animation_speed); WritePrivateProfileStringA("UI","Speed",number,preferences);
    for(i=0;i<3;i++) {
        wsprintfA(section,"Font%d",i);
        WritePrivateProfileStringA(section,"Face",role_fonts[i].lfFaceName,preferences);
        wsprintfA(number,"%d",role_points[i]); WritePrivateProfileStringA(section,"Size",number,preferences);
        wsprintfA(number,"%lu",role_colors[i]); WritePrivateProfileStringA(section,"Color",number,preferences);
        WritePrivateProfileStringA(section,"Bold",role_fonts[i].lfWeight>=FW_BOLD ? "1":"0",preferences);
        WritePrivateProfileStringA(section,"Italic",role_fonts[i].lfItalic ? "1":"0",preferences);
        WritePrivateProfileStringA(section,"Underline",role_fonts[i].lfUnderline ? "1":"0",preferences);
        WritePrivateProfileStringA(section,"Strikeout",role_fonts[i].lfStrikeOut ? "1":"0",preferences);
    }
}
static void default_styles(void)
{
    int i;
    for(i=0;i<3;i++) {
        ZeroMemory(&role_fonts[i],sizeof(LOGFONTA)); lstrcpyA(role_fonts[i].lfFaceName,"Arial");
        role_fonts[i].lfCharSet=ANSI_CHARSET; role_fonts[i].lfWeight=FW_NORMAL; role_points[i]=10;
    }
    role_colors[0]=RGB(20,65,130); role_colors[1]=role_colors[2]=RGB(0,0,0);
}
static void load_preferences(void)
{
    char section[20], *end;
    int i;
    GetModuleFileNameA(NULL,preferences,sizeof(preferences));
    end=strrchr(preferences,'\\'); if(end) end[1]=0; else preferences[0]=0;
    if(lstrlenA(preferences)>MAX_PATH-45) { preferences[0]=0; return; }
    {
        char previous[MAX_PATH];
        lstrcpyA(previous,preferences);
        lstrcatA(previous,"retrogpt.ini");
        lstrcatA(preferences,"retroprompt.ini");
        if(GetFileAttributesA(preferences)==INVALID_FILE_ATTRIBUTES &&
           GetFileAttributesA(previous)!=INVALID_FILE_ATTRIBUTES)
            CopyFileA(previous,preferences,TRUE);
    }
    GetPrivateProfileStringA("UI","Browser","",browser_path,sizeof(browser_path),preferences);
    GetPrivateProfileStringA("Connection","Address","",server_ip,sizeof(server_ip),preferences);
    GetPrivateProfileStringA("Connection","Code","",access_code,sizeof(access_code),preferences);
    remember_access=lstrlenA(access_code)==12;
    english=(int)GetPrivateProfileIntA("UI","English",1,preferences)!=0;
    ui_language=(int)GetPrivateProfileIntA("UI","Language",english,preferences); if(ui_language<0 || ui_language>5) ui_language=0;
    english=ui_language!=0;
    auto_connect=GetPrivateProfileIntA("Connection","AutoConnect",1,preferences)!=0;
    auto_reconnect=GetPrivateProfileIntA("Connection","AutoReconnect",1,preferences)!=0;
    send_ctrl=GetPrivateProfileIntA("UI","SendCtrl",0,preferences)!=0;
    confirm_delete=GetPrivateProfileIntA("UI","ConfirmDelete",1,preferences)!=0;
    quota_visible=GetPrivateProfileIntA("UI","Quota",1,preferences)!=0;
    ui_points=GetPrivateProfileIntA("UI","InterfacePoints",0,preferences);
    if(ui_points!=9 && ui_points!=10 && ui_points!=12) ui_points=0;
    input_background=GetPrivateProfileIntA("UI","InputBackground",0xffffffUL,preferences);
    chat_background=GetPrivateProfileIntA("UI","Background",0xffffffUL,preferences);
    animation_speed=(int)GetPrivateProfileIntA("UI","Speed",40,preferences);
    if(animation_speed!=0 && animation_speed!=20 && animation_speed!=40 && animation_speed!=80) animation_speed=40;
    default_styles();
    for(i=0;i<3;i++) {
        wsprintfA(section,"Font%d",i);
        GetPrivateProfileStringA(section,"Face","Arial",role_fonts[i].lfFaceName,LF_FACESIZE,preferences);
        role_points[i]=(int)GetPrivateProfileIntA(section,"Size",10,preferences);
        if(role_points[i]<6 || role_points[i]>40) role_points[i]=10;
        if(i==2 && role_points[i]>36) role_points[i]=36;
        role_colors[i]=(COLORREF)GetPrivateProfileIntA(section,"Color",role_colors[i],preferences);
        role_fonts[i].lfWeight=GetPrivateProfileIntA(section,"Bold",0,preferences) ? FW_BOLD : FW_NORMAL;
        role_fonts[i].lfItalic=(BYTE)(GetPrivateProfileIntA(section,"Italic",0,preferences)!=0);
        role_fonts[i].lfUnderline=(BYTE)(GetPrivateProfileIntA(section,"Underline",0,preferences)!=0);
        role_fonts[i].lfStrikeOut=(BYTE)(GetPrivateProfileIntA(section,"Strikeout",0,preferences)!=0);
    }
}
static void rtf_face(char *out,const char *face)
{
    const unsigned char *p;
    char escaped[8];
    out[0]=0;
    for(p=(const unsigned char *)face;*p;p++) {
        if(*p==';') continue;
        wsprintfA(escaped,"\\'%02x",*p); lstrcatA(out,escaped);
    }
}
static void style_rtf(const char *source)
{
    char header[700], face0[140],face1[140],paragraph[100];
    const char *p;
    char *out;
    int role,n;
    rtf_face(face0,role_fonts[0].lfFaceName); rtf_face(face1,role_fonts[1].lfFaceName);
    wsprintfA(header,"{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0 %s;}{\\f1 %s;}}{\\colortbl ;\\red%u\\green%u\\blue%u;\\red%u\\green%u\\blue%u;\\red90\\green90\\blue90;}\\viewkind4\\uc1 ",
        face0,face1,GetRValue(role_colors[0]),GetGValue(role_colors[0]),GetBValue(role_colors[0]),GetRValue(role_colors[1]),GetGValue(role_colors[1]),GetBValue(role_colors[1]));
    lstrcpyA(target_rtf,header); out=target_rtf+lstrlenA(target_rtf);
    p=strstr(source,"\\pard"); if(!p) p="}";
    while(*p && out-target_rtf<199800) {
        if(!strncmp(p,"\\cf1\\f0\\fs20",12) || !strncmp(p,"\\cf2\\f0\\fs20",12) || !strncmp(p,"\\cf3\\f0\\fs20",12)) {
            role=p[3]=='1' ? 0 : 1;
            wsprintfA(paragraph,"\\cf%c\\f%d\\fs%d\\b%d\\i%d\\ul%d\\strike%d",p[3],role,role_points[role]*2,role_fonts[role].lfWeight>=FW_BOLD,role_fonts[role].lfItalic!=0,role_fonts[role].lfUnderline!=0,role_fonts[role].lfStrikeOut!=0);
            n=lstrlenA(paragraph); CopyMemory(out,paragraph,n); out+=n; p+=12;
        } else *out++=*p++;
    }
    *out=0;
}
static DWORD CALLBACK stream_read(DWORD cookie,LPBYTE buffer,LONG count,LONG *read)
{
    const char **cursor;
    int n;
    cursor=(const char **)cookie; n=lstrlenA(*cursor); if(n>count) n=(int)count;
    CopyMemory(buffer,*cursor,n); *cursor+=n; *read=n; return 0;
}
static DWORD CALLBACK stream_write(DWORD cookie,LPBYTE buffer,LONG count,LONG *written)
{
    (void)cookie;
    if(count<0 || piece_size+(unsigned long)count>=sizeof(piece_rtf)) { *written=0; return 1; }
    CopyMemory(piece_rtf+piece_size,buffer,count); piece_size+=count; piece_rtf[piece_size]=0;
    *written=count; return 0;
}
static void load_rtf(HWND box,const char *text,WPARAM flags)
{
    EDITSTREAM stream;
    const char *cursor;
    cursor=text; ZeroMemory(&stream,sizeof(stream)); stream.dwCookie=(DWORD)&cursor; stream.pfnCallback=stream_read;
    SendMessageA(box,EM_STREAMIN,flags,(LPARAM)&stream);
}
static int rich_length(HWND box)
{
    CHARRANGE old,end;
    SendMessageA(box,EM_EXGETSEL,0,(LPARAM)&old); end.cpMin=0; end.cpMax=-1;
    SendMessageA(box,EM_EXSETSEL,0,(LPARAM)&end); SendMessageA(box,EM_EXGETSEL,0,(LPARAM)&end);
    SendMessageA(box,EM_EXSETSEL,0,(LPARAM)&old); return (int)end.cpMax;
}
static void bottom(void)
{
    CHARRANGE selection;
    selection.cpMin=selection.cpMax=rich_length(output_box);
    SendMessageA(output_box,EM_EXSETSEL,0,(LPARAM)&selection);
    SendMessageA(output_box,EM_SCROLLCARET,0,0);
    internal_scroll=1; SendMessageA(output_box,WM_VSCROLL,SB_BOTTOM,0); internal_scroll=0;
}
static void animate_step(int immediate)
{
    CHARRANGE selection, range;
    EDITSTREAM stream;
    int line, nowline, next;
    PARAFORMAT paragraph;
    if(!animating) return;
    line=(int)SendMessageA(output_box,EM_GETFIRSTVISIBLELINE,0,0);
    SendMessageA(output_box,EM_EXGETSEL,0,(LPARAM)&selection);
    next=animation_advance(revealed,target_length,animation_speed,immediate);
    range.cpMin=0; range.cpMax=next;
    SendMessageA(target_box,EM_EXSETSEL,0,(LPARAM)&range);
    piece_size=0; ZeroMemory(&stream,sizeof(stream)); stream.pfnCallback=stream_write;
    SendMessageA(target_box,EM_STREAMOUT,SF_RTF | SFF_SELECTION,(LPARAM)&stream);
    if(stream.dwError) { animating=0; return; }
    /* RTF selection streaming can omit the final paragraph properties.
       Capture them explicitly from the last revealed character. */
    range.cpMin=next>0 ? next-1:0; range.cpMax=next;
    SendMessageA(target_box,EM_EXSETSEL,0,(LPARAM)&range);
    ZeroMemory(&paragraph,sizeof(paragraph)); paragraph.cbSize=sizeof(paragraph);
    SendMessageA(target_box,EM_GETPARAFORMAT,0,(LPARAM)&paragraph);
    SendMessageA(output_box,WM_SETREDRAW,FALSE,0);
    load_rtf(output_box,piece_rtf,SF_RTF);
    SendMessageA(output_box,EM_EXSETSEL,0,(LPARAM)&range);
    SendMessageA(output_box,EM_SETPARAFORMAT,0,(LPARAM)&paragraph);
    SendMessageA(output_box,EM_EXSETSEL,0,(LPARAM)&selection);
    if(follow_latest) bottom();
    else { nowline=(int)SendMessageA(output_box,EM_GETFIRSTVISIBLELINE,0,0); SendMessageA(output_box,EM_LINESCROLL,0,line-nowline); }
    SendMessageA(output_box,WM_SETREDRAW,TRUE,0);
    RedrawWindow(output_box,NULL,NULL,RDW_INVALIDATE);
    revealed=next; animating=revealed<target_length;
    if(!!IsWindowEnabled(instant_button)!=!!animating) EnableWindow(instant_button,animating);
    if(!animating) SetWindowTextA(status_box,snapshot.status);
}
/* Compare successive targets from the same RichEdit, never ANSI WM_GETTEXT
   lengths against RichEdit character positions (CR/LF conventions differ). */
static char animation_target[30001];
static int animation_target_size;
static void present_snapshot(int changed)
{
    int line,nowline,n,can_animate;
    CHARRANGE selection;
    TEXTRANGEA range;
    static char incoming[30001];
    SendMessageA(output_box,EM_EXGETSEL,0,(LPARAM)&selection);
    line=(int)SendMessageA(output_box,EM_GETFIRSTVISIBLELINE,0,0);
    style_rtf(snapshot.text); load_rtf(target_box,target_rtf,SF_RTF);
    range.chrg.cpMin=0; range.chrg.cpMax=30000; range.lpstrText=incoming;
    n=(int)SendMessageA(target_box,EM_GETTEXTRANGE,0,(LPARAM)&range);
    if(n<0) n=0;
    if(n>30000) n=30000;
    incoming[n]=0;
    while(n>0 && (incoming[n-1]=='\r' || incoming[n-1]=='\n')) incoming[--n]=0;
    target_length=n;
    can_animate=(action=='P' || animating) && !changed && animation_speed && n>0;
    revealed=animation_position(animation_target,animation_target_size,incoming,n,revealed,can_animate);
    memcpy(animation_target,incoming,n+1); animation_target_size=n;
    animating=can_animate && revealed<n;
    if(!!IsWindowEnabled(instant_button)!=!!animating) EnableWindow(instant_button,animating);
    if(rendered_background!=chat_background) {
        SendMessageA(output_box,EM_SETBKGNDCOLOR,0,chat_background); rendered_background=chat_background;
    }
    if(animating) return;
    SendMessageA(output_box,WM_SETREDRAW,FALSE,0); load_rtf(output_box,target_rtf,SF_RTF);
    SendMessageA(output_box,EM_EXSETSEL,0,(LPARAM)&selection);
    if(follow_latest) bottom();
    else if(!changed) { nowline=(int)SendMessageA(output_box,EM_GETFIRSTVISIBLELINE,0,0); SendMessageA(output_box,EM_LINESCROLL,0,line-nowline); }
    SendMessageA(output_box,WM_SETREDRAW,TRUE,0);
    RedrawWindow(output_box,NULL,NULL,RDW_INVALIDATE);
}

static void diagnostic_stamp(char *out)
{
    SYSTEMTIME time;
    GetLocalTime(&time);
    wsprintfA(out,"%04u-%02u-%02u %02u:%02u:%02u",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond);
}
static void show_diagnostics(HWND window)
{
    static char text[31000];
    const char *state;
    state=busy && !connected ? "Reconnecting...":connected ? "Connected":"Disconnected";
    wsprintfA(text,"%s: %s\r\n%s: %s\r\n\r\n%s: %s\r\n%s\r\n\r\n%s",
        tr("Current connection"),tr(state),tr("Last check"),last_check_stamp[0] ? last_check_stamp:tr("None"),
        tr("Last recorded error"),last_error_stamp[0] ? last_error_stamp:tr("None"),last_diagnostic,
        tr("TLS 1.2. Relay log: donnees/events.log."));
    MessageBoxA(window,text,"Diagnostics",MB_OK);
}
