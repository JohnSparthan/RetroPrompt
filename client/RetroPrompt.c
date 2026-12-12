/* RetroPrompt 1.0 native client. GCC/MinGW, Win32 ANSI, Winsock 1.1. */
#include <windows.h>
#include <winsock.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <richedit.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "protocol.h"


#define ID_INPUT 101
#define ID_TEST 102
#define ID_OUTPUT 103
#define ID_QUOTA 110
#define ID_COPY 111
#define ID_SAVE 112
#define ID_FONT 113
#define ID_LOAD 120
#define ID_CHATS 121
#define ID_NEW 122
#define ID_OPEN 123
#define ID_RENAME 124
#define ID_DELETE 125
#define ID_PREV 126
#define ID_NEXT 127
#define ID_TITLE 128
#define ID_PAGE 129
static HWND chats_box;
static HWND prev_button, next_button, page_box;
static char active_id[33], request_id[33], action, export_path[MAX_PATH];
static unsigned long current_page, page_count, chat_count;
static int loaded;
static Snapshot snapshot, incoming_snapshot;
static char chat_ids[MAX_CHATS][33];
static HWND input_box, output_box, test_button;
static HINSTANCE app_instance;
/* R10 framed requests; bounded snapshots and streamed full exports. */
#define WM_NETWORK_DONE (WM_APP + 1)
#define WAIT_MS 180000UL
static HWND status_box, quota_box;
static HFONT chat_font;
static char last_reply[29000], quota_text[1001];
static unsigned char wire_reply[WIRE_CAP];
static int network_ok;
static DWORD wait_ms;
static HANDLE worker_handle;
static char server_ip[32], request_text[4096], reply_text[29000], access_code[13], payload[16500];
static int busy, blocked, reply_ok;
static volatile LONG closing;
static int menu_active, request_top, network_deferred;
static int chat_pins[MAX_CHATS];
static HFONT send_font;
static char chat_titles[MAX_CHATS][81];

enum { ID_PICK_MODEL=500, ID_PICK_EFFORT, ID_FIND, ID_ARCHIVES, ID_TRASH,
       ID_PIN, ID_ARCHIVE, ID_TRANSLATE, ID_TRANSLATE_SEL, ID_SUMMARY, ID_FROM_SUMMARY, ID_BACKUP_LOCAL, ID_RESTORE_LOCAL, ID_FILES, ID_EXPORT_ZIP };
static HWND pick_model, pick_effort, effort_label;
static int pick_dirty=1, find_offset;
static char find_scope[48], find_query[81], result_data[16000], open_result[64];
static HWND search_window;
static char search_chat[33],asset_key[33];
static int hit_total,hit_local;
static volatile LONG cancel_transfer;
static void close_search(void);
static void sync_pickers(void);
#define ID_CONNECT 140
#define ID_EFFORT 276
#define ID_REFRESH_MODELS 277
#define ID_MODEL 141
#define ID_CONTEXT 142
#define ID_STOP 143
#define ID_LATEST 144
#define ID_QUOTAVIEW 145
#define ID_HELP 146
#define ID_EXIT 147
#define ID_ABOUT 148
#define ID_SIZE8 150
static HWND stop_button, latest_button, model_box;
static int running, follow_latest=1, stop_pending, modal, quota_visible=1;
static unsigned long shown_revision=0xffffffffUL;
static HMENU main_menu;
static char setting_value[16001];
static void start_request(HWND window, char operation);
static HWND control(HWND parent,LPCSTR kind,LPCSTR text,DWORD style,int x,int y,int w,int h,int id);
#include "client_runtime.h"
#include "drafts.h"
static void enable_changed(HWND w,int enabled)
{
    enabled=enabled!=0;
    if(IsWindowEnabled(w)!=enabled) EnableWindow(w,enabled);
}
#define EnableWindow enable_changed
static char pending_nav;
static void update_controls(void)
{
    int ready, chat;
    unsigned int ids[9];
    int i;
    ready=(!busy || action=='P') && !running; chat=ready && loaded && connected && active_id[0];
    EnableWindow(test_button,chat && !blocked);
    EnableWindow(stop_button,running || (busy && (action=='A' || action=='E')));
    EnableWindow(chats_box,ready && loaded);
    EnableWindow(pick_model, chat);
    EnableWindow(pick_effort, chat && snapshot.efforts[0]);
    EnableWindow(attach_button,chat && snapshot.vision);
    EnableWindow(input_box,loaded && active_id[0] && !(busy && action=='A'));
    EnableWindow(prev_button,(!busy || action=='P') && loaded && current_page>0);
    EnableWindow(next_button,(!busy || action=='P') && loaded && current_page+1<page_count);
    EnableWindow(latest_button,(!busy || action=='P') && loaded && active_id[0]);
    EnableWindow(first_button,(!busy || action=='P') && loaded && active_id[0]);
    CheckMenuRadioItem(main_menu,ID_UI_BASE,ID_UI_BASE+5,ID_UI_BASE+ui_language,MF_BYCOMMAND);
    for(i=0;i<6;i++) CheckMenuItem(main_menu,ID_CHAT_BASE+i,MF_BYCOMMAND | (!strcmp(snapshot.language,language_codes[i]) ? MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(main_menu,ID_QUOTAVIEW,MF_BYCOMMAND | (quota_visible ? MF_CHECKED:MF_UNCHECKED));
    CheckMenuRadioItem(main_menu,ID_SPEED0,ID_SPEED0+3,ID_SPEED0+(animation_speed==0 ? 0:animation_speed==20 ? 1:animation_speed==40 ? 2:3),MF_BYCOMMAND);
    EnableMenuItem(main_menu,ID_PREFS,MF_BYCOMMAND | (ready ? MF_ENABLED:MF_GRAYED));
    ids[0]=ID_CONNECT; ids[1]=ID_LOAD; ids[2]=ID_QUOTA;
    for(i=0;i<3;i++) EnableMenuItem(main_menu,ids[i],MF_BYCOMMAND | (ready ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(main_menu,ID_NEW,MF_BYCOMMAND | (ready && loaded ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(main_menu,ID_REFRESH_MODELS,MF_BYCOMMAND | (chat ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(main_menu,ID_EFFORT,MF_BYCOMMAND | (chat ? MF_ENABLED:MF_GRAYED));
    ids[0]=ID_RENAME; ids[1]=ID_DELETE; ids[2]=ID_MODEL; ids[3]=ID_CONTEXT; ids[4]=ID_SAVE;
    for(i=0;i<5;i++) EnableMenuItem(main_menu,ids[i],MF_BYCOMMAND | (chat ? MF_ENABLED : MF_GRAYED));
    EnableMenuItem(main_menu,ID_FILES,MF_BYCOMMAND | (chat ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(main_menu,ID_EXPORT_ZIP,MF_BYCOMMAND | (chat ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(main_menu,ID_COPY_ALL,MF_BYCOMMAND | (chat ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(main_menu,ID_SAVE_REPLY,MF_BYCOMMAND | (chat && last_reply[0] ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(main_menu,ID_INSTANT,MF_BYCOMMAND | (animating ? MF_ENABLED:MF_GRAYED));
    EnableMenuItem(main_menu,ID_COPY,MF_BYCOMMAND | (last_reply[0] ? MF_ENABLED : MF_GRAYED));
}

static int at_bottom(void)
{
    SCROLLINFO scroll;
    if(current_page+1!=page_count) return 0;
    ZeroMemory(&scroll,sizeof(scroll)); scroll.cbSize=sizeof(scroll); scroll.fMask=SIF_ALL;
    if(!GetScrollInfo(output_box,SB_VERT,&scroll)) return 1;
    return scroll.nPos+(int)scroll.nPage>=scroll.nMax-2;
}

static void show_snapshot(void)
{
    unsigned long i;
    char label[260];
    int changed, list_changed;
    changed=lstrcmpA(active_id,snapshot.id) || current_page!=snapshot.page;
    if(changed || shown_revision!=snapshot.revision) {
        present_snapshot(changed); shown_revision=snapshot.revision;
    } else if(follow_latest && action=='O') bottom();
    lstrcpyA(active_id,snapshot.id); blocked=(int)snapshot.blocked; running=(int)snapshot.running;
    current_page=snapshot.page; page_count=snapshot.pages; chat_count=snapshot.count;
    list_changed=(unsigned long)SendMessageA(chats_box,CB_GETCOUNT,0,0)!=chat_count;
    for(i=0;i<chat_count && !list_changed;i++)
        if(chat_pins[i]!=snapshot.chats[i].pinned || strcmp(chat_ids[i],snapshot.chats[i].id) || strcmp(chat_titles[i],snapshot.chats[i].title)) list_changed=1;
    if(list_changed) {
        SendMessageA(chats_box,WM_SETREDRAW,FALSE,0);
        SendMessageA(chats_box,CB_RESETCONTENT,0,0);
        for(i=0;i<chat_count;i++) {
            chat_pins[i]=snapshot.chats[i].pinned;
            lstrcpyA(chat_ids[i],snapshot.chats[i].id);
            lstrcpynA(chat_titles[i],snapshot.chats[i].title,sizeof(chat_titles[i]));
            SendMessageA(chats_box,CB_ADDSTRING,0,(LPARAM)snapshot.chats[i].title);
        }
        SendMessageA(chats_box,WM_SETREDRAW,TRUE,0);
        InvalidateRect(chats_box,NULL,FALSE);
    }
    for(i=0;i<chat_count;i++) if(!strcmp(active_id,chat_ids[i])) {
        if(SendMessageA(chats_box,CB_GETCURSEL,0,0)!=(LRESULT)i) SendMessageA(chats_box,CB_SETCURSEL,i,0);
        wsprintfA(label,"RetroPrompt 1.0 - %s",snapshot.chats[i].title);
        SetWindowTextA(GetParent(output_box),label);
    }
    lstrcpyA(last_reply,snapshot.last);
    if(pick_dirty) sync_pickers();
    wsprintfA(label,tr("Page %lu of %lu"),page_count ? current_page+1 : 0,page_count);
    SetWindowTextA(page_box,label);
    SetWindowTextA(status_box,animating && !running ? (english ? "Reply received; displaying text...":"Reponse recue ; affichage du texte...") : snapshot.status);
    loaded=1;
}

static int wait_socket(SOCKET sock, int writing, DWORD start)
{
    fd_set ready, errors;
    struct timeval timeout;
    DWORD elapsed;
    int n;
    for(;;) {
        if((action=='E' && InterlockedCompareExchange(&cancel_transfer,0,0)) || InterlockedCompareExchange(&closing,0,0)) { WSASetLastError(WSAEINTR); return 0; }
        elapsed=GetTickCount()-start;
        if(elapsed>=wait_ms) { WSASetLastError(WSAETIMEDOUT); return 0; }
        timeout.tv_sec=0;
        timeout.tv_usec=(wait_ms-elapsed>100UL ? 100UL:wait_ms-elapsed)*1000;
        FD_ZERO(&ready); FD_SET(sock,&ready);
        FD_ZERO(&errors); FD_SET(sock,&errors);
        n=select(0,writing ? NULL:&ready,writing ? &ready:NULL,&errors,&timeout);
        if(n!=0) break;
    }
    if (n == SOCKET_ERROR) return 0;
    if (FD_ISSET(sock, &errors)) {
        int error, size;
        error = 0; size = sizeof(error);
        if (getsockopt(sock, SOL_SOCKET, SO_ERROR, (char *)&error, &size) == 0)
            WSASetLastError(error ? error : WSAECONNREFUSED);
        return 0;
    }
    return 1;
}

#include "tls_transport.h"

static int commit_download(const char *temp,const char *dest)
{
    char backup[MAX_PATH];
    if(GetFileAttributesA(dest)==0xffffffffUL) return MoveFileA(temp,dest);
    if(strlen(temp)+5>=MAX_PATH) return 0;
    lstrcpyA(backup,temp); lstrcatA(backup,".old");
    if(!MoveFileA(dest,backup)) return 0;
    if(!MoveFileA(temp,dest)) { MoveFileA(backup,dest); return 0; }
    DeleteFileA(backup); return 1;
}
static DWORD WINAPI network_worker(LPVOID parameter)
{
    WSADATA data;
    SOCKET sock;
    struct sockaddr_in address;
    DWORD start;
    u_long nonblocking, size_net, size;
    char header[8],temporary[MAX_PATH]="",folder[MAX_PATH],*slash;
    int error, option_size, started, n;
    HANDLE export_file, upload_file;
    DWORD upload_size, got, sent_bytes;
    char upload_buffer[16384];
    int prompt_length, name_length;
    DWORD written;
    u_long remaining, chunk;
    unsigned long pos;
    const char *stage;
    HWND window;
    window = (HWND)parameter;
    sock = INVALID_SOCKET; started = 0; export_file = INVALID_HANDLE_VALUE; upload_file=INVALID_HANDLE_VALUE;
    stage = "initialisation";
    error = WSAStartup(MAKEWORD(1, 1), &data);
    if (error) goto failed;
    started = 1;
    if (data.wVersion != MAKEWORD(1, 1)) { error = WSAVERNOTSUPPORTED; goto failed; }
    ZeroMemory(&address, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(8765);
    address.sin_addr.s_addr = inet_addr(server_ip);
    if (address.sin_addr.s_addr == INADDR_NONE || address.sin_addr.s_addr == 0) {
        lstrcpyA(reply_text, "Adresse IPv4 invalide. Exemple : 192.168.1.10");
        goto finish;
    }
    sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) goto socket_failed;
    nonblocking = 1;
    if (ioctlsocket(sock, FIONBIO, &nonblocking) == SOCKET_ERROR) goto socket_failed;
    start = GetTickCount();
    stage = "connexion";
    n = connect(sock, (struct sockaddr *)&address, sizeof(address));
    if (n == SOCKET_ERROR) {
        if (WSAGetLastError() != WSAEWOULDBLOCK) goto socket_failed;
        if (!wait_socket(sock, 1, start)) goto socket_failed;
        error = 0; option_size = sizeof(error);
        if (getsockopt(sock, SOL_SOCKET, SO_ERROR, (char *)&error, &option_size)
                == SOCKET_ERROR) goto socket_failed;
        if (error) goto failed;
    }
    stage = "TLS";
    if (!begin_tls(sock,start)) goto finish;
    CopyMemory(header,"R10",3); header[3]=action=='o' ? 'O' : action=='p' ? 'Z' : action=='s' ? 'S' :
        action=='h' ? 'H' : action=='t' ? 'T' : action;
    if(action=='A' && image_path[0]) {
        upload_file=CreateFileA(image_path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        if(upload_file==INVALID_HANDLE_VALUE) { lstrcpyA(reply_text,"Image inaccessible / image unavailable."); goto finish; }
        upload_size=GetFileSize(upload_file,NULL);
        if(!upload_size || upload_size>8UL*1024UL*1024UL) { lstrcpyA(reply_text,"Image : maximum 8 Mo / 8 MB."); goto finish; }
        prompt_length=lstrlenA(request_text); name_length=lstrlenA(image_name); if(name_length>255) name_length=255;
        header[3]='B'; size_net=htonl(13+32+4+prompt_length+4+name_length+upload_size); CopyMemory(header+4,&size_net,4);
        if(!transfer(sock,header,8,1,start) || !transfer(sock,payload,13,1,start) || !transfer(sock,request_id,32,1,start)) goto socket_failed;
        size_net=htonl(prompt_length);
        if(!transfer(sock,(char *)&size_net,4,1,start) || !transfer(sock,request_text,prompt_length,1,start)) goto socket_failed;
        size_net=htonl(name_length);
        if(!transfer(sock,(char *)&size_net,4,1,start) || !transfer(sock,image_name,name_length,1,start)) goto socket_failed;
        sent_bytes=0;
        while(sent_bytes<upload_size) {
            chunk=upload_size-sent_bytes; if(chunk>sizeof(upload_buffer)) chunk=sizeof(upload_buffer);
            if(!ReadFile(upload_file,upload_buffer,chunk,&got,NULL) || got!=chunk) { lstrcpyA(reply_text,"Lecture image interrompue / image read failed."); goto finish; }
            if(!transfer(sock,upload_buffer,(int)got,1,start)) goto socket_failed;
            sent_bytes+=got; PostMessageA(window,WM_UPLOAD_PROGRESS,(WPARAM)((sent_bytes*100UL)/upload_size),0);
        }
    } else {
        size_net=htonl((u_long)lstrlenA(payload)); CopyMemory(header+4,&size_net,4);
        if(!transfer(sock,header,8,1,start) || !transfer(sock,payload,lstrlenA(payload),1,start)) goto socket_failed;
    }
    if (br_sslio_flush(&secure_stream)<0) goto socket_failed;
    if (!transfer(sock, header, 8, 0, start)) goto socket_failed;
    if (header[0]!='R' || header[1]!='1' || header[2]!='0' ||
        (header[3]!='S' && header[3]!='E' && header[3]!='U' && header[3]!='X' && header[3]!='W')) {
        lstrcpyA(reply_text, "Reponse incompatible. Utilise le relais RetroPrompt 1.0.");
        goto finish;
    }
    if ((header[3]=='X' && action!='X' && action!='Y' && action!='E') || ((action=='X' || action=='Y' || action=='E') && header[3]=='S')) {
        lstrcpyA(reply_text,"Type de reponse incompatible avec la demande."); goto finish;
    }
    CopyMemory(&size_net, header + 4, 4);
    size = ntohl(size_net);
    if (header[3]=='X' && (action=='X' || action=='Y' || action=='E')) {
        if (size>0x7fffffffUL) { lstrcpyA(reply_text,"Export trop volumineux."); goto finish; }
        if(action=='E') {
            lstrcpyA(folder,export_path); slash=strrchr(folder,'\\'); if(!slash) goto finish;
            slash[1]=0;
            if(!GetTempFileNameA(folder,"RGT",0,temporary)) {
                lstrcpyA(reply_text,"Impossible de creer le fichier exporte."); goto finish;
            }
        }
        export_file=CreateFileA(action=='E' ? temporary:export_path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if (export_file==INVALID_HANDLE_VALUE) {
            lstrcpyA(reply_text,"Impossible de creer le fichier exporte."); goto finish;
        }
        remaining=size;
        while (remaining) {
            chunk=remaining>24000UL ? 24000UL : remaining;
            if (!transfer(sock,(char *)wire_reply,(int)chunk,0,start)) goto socket_failed;
            pos=0;
            while (pos<chunk) {
                if (!WriteFile(export_file,wire_reply+pos,chunk-pos,&written,NULL) || !written) {
                    lstrcpyA(reply_text,"Ecriture impossible. Le fichier exporte est incomplet."); goto finish;
                }
                pos+=written;
            }
            remaining-=chunk;
            if(action=='E') PostMessageA(window,WM_UPLOAD_PROGRESS,(WPARAM)(100.0*(size-remaining)/size),(LPARAM)size);
        }
        if (!FlushFileBuffers(export_file)) {
            lstrcpyA(reply_text,"Erreur disque. Verifie le fichier exporte."); goto finish;
        }
        if (!CloseHandle(export_file)) {
            export_file=INVALID_HANDLE_VALUE;
            lstrcpyA(reply_text,"Erreur de fermeture du fichier exporte."); goto finish;
        }
        export_file=INVALID_HANDLE_VALUE;
        if(action=='E' && (InterlockedCompareExchange(&cancel_transfer,0,0) || !commit_download(temporary,export_path))) {
            lstrcpyA(reply_text,"Transfert incomplet."); goto finish;
        }
        network_ok=1; reply_ok=1;
        goto finish;
    }
    if (!size || size > sizeof(wire_reply)) {
        lstrcpyA(reply_text, "Taille de reponse invalide."); goto finish;
    }
    if (!transfer(sock,(char *)wire_reply,(int)size,0,start)) goto socket_failed;
    if(header[3]=='W' && action=='W' && size<sizeof(result_data)) {
        memcpy(result_data,wire_reply,size); result_data[size]=0;
        network_ok=reply_ok=1; goto finish;
    }
    if (header[3]=='U') {
        auth_failed=1;
        pos=0;
        if (!get_field(wire_reply,size,&pos,reply_text,sizeof(reply_text)) || pos!=size)
            lstrcpyA(reply_text,"Reponse invalide.");
        goto finish;
    }
    if (!unpack_snapshot(wire_reply,size,&incoming_snapshot)) {
        lstrcpyA(reply_text,"Reponse mal formee. Utilise le relais 1.0."); goto finish;
    }
    lstrcpyA(quota_text,incoming_snapshot.quota);
    if (header[3]=='E') lstrcpyA(reply_text,incoming_snapshot.status);
    network_ok = 1;
    reply_ok = (header[3] == 'S');
    goto finish;
 socket_failed:
    if (!strcmp(stage,"TLS")) {
        wsprintfA(reply_text,english ? "TLS error (%d). Check the Windows 98 clock and prepare the folder from this relay." : "Echec TLS (%d). Verifier RETRO.CER, la date et le relais 1.0.",br_ssl_engine_last_error(&client.eng)); goto finish;
    }
    error = WSAGetLastError();
    if (error==WSAETIMEDOUT) { strcpy(reply_text,english ? "Connection timed out. Check the relay IPv4 address, Private network profile and firewall (TCP 8765)." : "Delai de connexion depasse. Verifier IPv4, relais actif et pare-feu prive TCP 8765."); goto finish; }
 failed:
    wsprintfA(reply_text,
        "Echec reseau (%s), code %d.\r\nRecharge les chats pour retrouver les echanges sauvegardes. Aucun renvoi automatique.\r\nSi un export etait en cours, son fichier peut etre incomplet.",stage,error);
 finish:
    if(upload_file!=INVALID_HANDLE_VALUE) CloseHandle(upload_file);
    if (export_file!=INVALID_HANDLE_VALUE) CloseHandle(export_file);
    if(temporary[0]) DeleteFileA(temporary);
    if (sock != INVALID_SOCKET) closesocket(sock);
    if (started) WSACleanup();
    if(!InterlockedCompareExchange(&closing,0,0)) PostMessageA(window, WM_NETWORK_DONE, 0, 0);
    return 0;
}


static void copy_response(HWND window,int all)
{
    char folder[MAX_PATH];
    if(busy || running || !loaded || (!all && !last_reply[0])) return;
    if(!GetTempPathA(sizeof(folder),folder) || !GetTempFileNameA(folder,"RGP",0,export_path)) return;
    clipboard_pending=all ? 2:1; export_rtf=0; start_request(window,all ? 'X':'Y');
    if(!busy) { clipboard_pending=0; DeleteFileA(export_path); }
}

static void change_font(HWND window)
{
    HDC dc;
    HFONT font, previous;
    CHARFORMAT2A format;
    int dpi;
    dc=GetDC(window); if(!dc) return;
    dpi=GetDeviceCaps(dc,LOGPIXELSY); ReleaseDC(window,dc);
    SendMessageA(input_box,EM_SETBKGNDCOLOR,0,input_background);
    role_fonts[2].lfHeight=-MulDiv(role_points[2],dpi,72);
    font=CreateFontIndirectA(&role_fonts[2]);
    if(!font) return;
    previous=chat_font; chat_font=font;
    SendMessageA(input_box,WM_SETFONT,(WPARAM)font,TRUE);
    ZeroMemory(&format,sizeof(format)); format.cbSize=sizeof(format); format.crBackColor=input_background; format.dwMask=CFM_BACKCOLOR|CFM_COLOR|CFM_FACE|CFM_SIZE|CFM_BOLD|CFM_ITALIC|CFM_UNDERLINE|CFM_STRIKEOUT;
    lstrcpynA(format.szFaceName,role_fonts[2].lfFaceName,LF_FACESIZE);
    format.yHeight=20L*role_points[2];
    format.dwEffects=(role_fonts[2].lfWeight>=FW_BOLD ? CFE_BOLD:0) | (role_fonts[2].lfItalic ? CFE_ITALIC:0)
        | (role_fonts[2].lfUnderline ? CFE_UNDERLINE:0) | (role_fonts[2].lfStrikeOut ? CFE_STRIKEOUT:0);
    format.crTextColor=role_colors[2]; SendMessageA(input_box,EM_SETCHARFORMAT,0,(LPARAM)&format);
    SendMessageA(input_box,EM_SETCHARFORMAT,SCF_ALL,(LPARAM)&format);
    SendMessageA(input_box,EM_SETBKGNDCOLOR,0,input_background);
    InvalidateRect(input_box,NULL,TRUE);
    if(loaded) present_snapshot(0);
    if(previous) DeleteObject(previous);

}

static void apply_interface_font(HWND window)
{
    HFONT previous=send_font;
    LOGFONTA lf;
    int index=ui_points==12 ? 2 : ui_points==10 ? 1:0;
    HWND child;
    HDC dc=GetDC(window);
    GetObjectA(GetStockObject(DEFAULT_GUI_FONT),sizeof(lf),&lf);
    lf.lfHeight=-MulDiv(ui_points,GetDeviceCaps(dc,LOGPIXELSY),72);
    ReleaseDC(window,dc);
    if(ui_points && !ui_fonts[index]) ui_fonts[index]=CreateFontIndirectA(&lf);
    ui_font=ui_points ? ui_fonts[index]:NULL;
    GetObjectA(ui_font ? (HGDIOBJ)ui_font:GetStockObject(DEFAULT_GUI_FONT),sizeof(lf),&lf);
    lf.lfWeight=FW_BOLD; send_font=CreateFontIndirectA(&lf);
    SendMessageA(test_button,WM_SETFONT,(WPARAM)(send_font ? send_font:GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    image_label_font();
    if(previous) DeleteObject(previous);
    for(child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)) {
        if(child!=image_label && child!=test_button && child!=input_box && child!=output_box && child!=target_box)
            SendMessageA(child,WM_SETFONT,(WPARAM)(ui_font ? ui_font:GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    }
}
static void fit_dialog(HWND window)
{
    RECT r,work; int x,y;
    if(!GetWindowRect(window,&r) || !SystemParametersInfoA(SPI_GETWORKAREA,0,&work,0)) return;
    x=r.left; y=r.top;
    if(r.right>work.right) x=work.right-(r.right-r.left);
    if(r.bottom>work.bottom) y=work.bottom-(r.bottom-r.top);
    if(x<work.left) x=work.left;
    if(y<work.top) y=work.top;
    SetWindowPos(window,NULL,x,y,0,0,SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static int choose_save(HWND window,const char *title);
static int choose_export(HWND window)
{
    return choose_save(window,"Exporter toute la conversation");
}

static int confirm_draft(HWND window) { return save_draft(window); }

static HWND control(HWND parent, LPCSTR kind, LPCSTR text, DWORD style,
                    int x, int y, int w, int h, int id)
{
    HWND child;
    child = CreateWindowExA(0, kind, (!lstrcmpA(kind,"EDIT") || !lstrcmpA(kind,"COMBOBOX")) ? text:tr(text), WS_CHILD | WS_VISIBLE | style,
        x, y, w, h, parent, (HMENU)id, app_instance, NULL);
    if (child)
        SendMessageA(child, WM_SETFONT,
                     (WPARAM)(ui_font ? ui_font:GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return child;
}

static int dialog_key(HWND window,MSG *msg)
{
    HWND focus,next;
    char kind[32];
    CHARRANGE selection;
    /* Consume the entire Tab key sequence before dialog handling or RichEdit.
       The combo's internal edit is normalized to its top-level control. */
    if((msg->message==WM_CHAR || msg->message==WM_KEYUP) && msg->wParam==VK_TAB)
        return 1;
    if(msg->message==WM_KEYDOWN && msg->wParam==VK_TAB &&
       !(GetKeyState(VK_CONTROL)&0x8000) && !(GetKeyState(VK_MENU)&0x8000)) {
        focus=GetFocus();
        if(focus && IsChild(window,focus)) {
            while(GetParent(focus)!=window) focus=GetParent(focus);
            next=GetNextDlgTabItem(window,focus,(GetKeyState(VK_SHIFT)&0x8000)!=0);
            if(next) {
                GetClassNameA(next,kind,sizeof(kind));
                if(!lstrcmpiA(kind,"RichEdit20A")) {
                    SendMessageA(next,EM_EXGETSEL,0,(LPARAM)&selection);
                    SetFocus(next);
                    SendMessageA(next,EM_EXSETSEL,0,(LPARAM)&selection);
                } else SetFocus(next);
            }
            return 1;
        }
    }
    return IsDialogMessageA(window,msg);
}
#include "client_actions.h"
#include "local_backup.h"

/* Small native modal windows keep infrequent controls out of the chat. */
static HWND dialog_window, dialog_edit, dialog_second, dialog_chats, dialog_remember;
static int dialog_kind, dialog_done, dialog_result;
static char dialog_value[16001], dialog_extra[32];

static void load_context(HWND window)
{
    OPENFILENAMEA ofn;
    char path[MAX_PATH];
    static char data[16004];
    static WCHAR unicode[16001];
    HANDLE file;
    DWORD size, got;
    int n, bytes;
    BOOL replaced;
    ZeroMemory(&ofn,sizeof(ofn)); path[0]=0;
    ofn.lStructSize=(DWORD)(offsetof(OPENFILENAMEA,lpTemplateName)+sizeof(ofn.lpTemplateName));
    ofn.hwndOwner=window; ofn.lpstrFilter="Texte (*.txt)\0*.txt\0\0";
    ofn.lpstrFile=path; ofn.nMaxFile=sizeof(path);
    ofn.Flags=OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if(!GetOpenFileNameA(&ofn)) return;
    file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE) goto failed;
    size=GetFileSize(file,NULL);
    if(size>16000 || !ReadFile(file,data,size,&got,NULL) || got!=size) { CloseHandle(file); goto failed; }
    CloseHandle(file); data[size]=0;
    if(size>=3 && (unsigned char)data[0]==239 && (unsigned char)data[1]==187 && (unsigned char)data[2]==191) {
        n=MultiByteToWideChar(CP_UTF8,0,data+3,(int)size-3,unicode,16000);
        if(!n) goto failed;
        replaced=FALSE;
        bytes=WideCharToMultiByte(1252,0,unicode,n,data,16000,NULL,&replaced);
        if(!bytes || replaced) {
            MessageBoxA(window,"Le fichier contient des caracteres non representables sous Windows 98. Enregistre-le en Windows-1252.","RetroPrompt",MB_OK); return;
        }
        size=(DWORD)bytes; data[size]=0;
    }
    if(memchr(data,0,(size_t)size)) goto failed;
    SetWindowTextA(dialog_edit,data);
    return;
failed:
    MessageBoxA(window,"Lecture impossible : fichier texte Windows-1252 ou UTF-8 avec BOM, maximum 16000 octets.","RetroPrompt",MB_OK);
}

static void fill_models(HWND combo,const char *selected)
{
    const char *p=snapshot.catalog,*label=snapshot.catalog_labels;
    char id[128],name[128],display[260]; int n,k,index;
    while(*p) {
        n=(int)strcspn(p,"\n"); k=(int)strcspn(label,"\n");
        if(n<1 || n>127 || k>127) return;
        memcpy(id,p,n); id[n]=0; memcpy(name,label,k); name[k]=0;
        if(k) wsprintfA(display,"%s (%s)",name,id);
        else lstrcpyA(display,id);
        index=(int)SendMessageA(combo,CB_ADDSTRING,0,(LPARAM)display);
        if(index>=0) {
            SendMessageA(combo,CB_SETITEMDATA,index,(LPARAM)(p-snapshot.catalog));
            if(!strcmp(id,selected)) SendMessageA(combo,CB_SETCURSEL,index,0);
        }
        p+=n; if(*p) p++;
        label+=k; if(*label) label++;
    }
}
static void selected_model(HWND combo,char *out)
{
    int index,offset,n;
    const char *p;
    out[0]=0;
    index=(int)SendMessageA(combo,CB_GETCURSEL,0,0);
    if(index<0) return;
    offset=(int)SendMessageA(combo,CB_GETITEMDATA,index,0);
    if(offset<0 || offset>=lstrlenA(snapshot.catalog)) return;
    p=snapshot.catalog+offset; n=(int)strcspn(p,"\n");
    if(n<1 || n>127) return;
    memcpy(out,p,n); out[n]=0;
}
static void sync_pickers(void)
{
    const char *p=snapshot.efforts;
    char level[32];
    int n, row;
    SendMessageA(pick_model,CB_RESETCONTENT,0,0);
    fill_models(pick_model,snapshot.model);
    if(snapshot.model[0] && SendMessageA(pick_model,CB_GETCURSEL,0,0)==CB_ERR) {
        char missing[180];
        wsprintfA(missing,"%s (?)",snapshot.model);
        row=SendMessageA(pick_model,CB_ADDSTRING,0,(LPARAM)missing);
        SendMessageA(pick_model,CB_SETITEMDATA,row,-1);
        SendMessageA(pick_model,CB_SETCURSEL,row,0);
    }
    SendMessageA(pick_effort,CB_RESETCONTENT,0,0);
    SendMessageA(pick_effort,CB_ADDSTRING,0,(LPARAM)tr(*p ? "Model default":"Non reglable"));
    SendMessageA(pick_effort,CB_SETCURSEL,0,0);
    while(*p) {
        n=(int)strcspn(p,"\r\n");
        if(n>0 && n<(int)sizeof(level)) {
            memcpy(level,p,n); level[n]=0;
            row=(int)SendMessageA(pick_effort,CB_ADDSTRING,0,(LPARAM)tr(level));
            SendMessageA(pick_effort,CB_SETITEMDATA,row,(LPARAM)(p-snapshot.efforts));
            if(!strcmp(level,snapshot.effort)) SendMessageA(pick_effort,CB_SETCURSEL,row,0);
        }
        p+=n; p+=strspn(p,"\r\n");
    }
    pick_dirty=0;
}

static LRESULT CALLBACK dialog_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    int selection;
    if(message==WM_COMMAND) {
        if(dialog_kind==ID_RENAME && LOWORD(wp)==12 && HIWORD(wp)==CBN_SELCHANGE) {
            selection=(int)SendMessageA(dialog_chats,CB_GETCURSEL,0,0);
            if(selection>=0 && selection<(int)snapshot.count) SetWindowTextA(dialog_edit,snapshot.chats[selection].title);
            return 0;
        }
        if(LOWORD(wp)==3) { load_context(window); return 0; }
        if(LOWORD(wp)==IDOK) {
            if(dialog_kind==ID_MODEL || dialog_kind==ID_EFFORT) {
                selection=(int)SendMessageA(dialog_edit,CB_GETCURSEL,0,0);
                if(selection<0) return 0;
                if(dialog_kind==ID_MODEL) selected_model(dialog_edit,dialog_value);
                else if(selection==0) dialog_value[0]=0;
                else SendMessageA(dialog_edit,CB_GETLBTEXT,selection,(LPARAM)dialog_value);
            } else GetWindowTextA(dialog_edit,dialog_value,sizeof(dialog_value));
            if(dialog_kind==ID_CONNECT) {
                GetWindowTextA(dialog_second,dialog_extra,sizeof(dialog_extra));
                if(lstrlenA(dialog_extra)!=12) {
                    MessageBoxA(window,"Le code du relais comporte 12 caracteres.","RetroPrompt",MB_OK); return 0;
                }
            }
            if(dialog_kind==ID_RENAME || dialog_kind==ID_DELETE) {
                selection=(int)SendMessageA(dialog_chats,CB_GETCURSEL,0,0);
                if(selection<0 || selection>=(int)snapshot.count || (dialog_kind==ID_RENAME && !has_text(dialog_value))) return 0;
                lstrcpyA(rename_id,snapshot.chats[selection].id);
            }
            if(dialog_kind==ID_CONNECT) remember_access=SendMessageA(dialog_remember,BM_GETCHECK,0,0)==BST_CHECKED;
            dialog_result=1; dialog_done=1; return 0;
        }
        if(LOWORD(wp)==IDCANCEL) { dialog_done=1; return 0; }
    }
    if(message==WM_CLOSE) { dialog_done=1; return 0; }
    return DefWindowProcA(window,message,wp,lp);
}

static int settings_dialog(HWND parent, int kind, const char *initial)
{
    MSG msg;
    RECT rect;
    int height, result, i;
    char item[128];
    const char *p, *title;
    dialog_kind=kind; dialog_done=0; dialog_result=0; modal=1;
    height=kind==ID_CONTEXT ? 430 : 260;
    title=kind==ID_CONNECT ? "Reseau - Connexion" : kind==ID_EFFORT ? "Reasoning effort" : kind==ID_MODEL ? "Parametres - Modele" :
        kind==ID_CONTEXT ? "Parametres - Synthese de contexte" : kind==ID_DELETE ? "Delete conversation" : "Titre de la conversation";
    GetWindowRect(parent,&rect);
    dialog_window=CreateWindowExA(WS_EX_DLGMODALFRAME,"RetroPromptDialog",tr(kind==ID_FIND ? "Rechercher":title),
        WS_POPUP | WS_CAPTION | WS_SYSMENU,rect.left+30,rect.top+40,620,height,parent,NULL,app_instance,NULL);
    if(!dialog_window) { modal=0; return 0; }
    if(kind==ID_CONNECT) {
        control(dialog_window,"STATIC","Adresse IPv4 du serveur Windows 11 (TCP 8765) :",0,12,12,570,22,0);
        dialog_edit=control(dialog_window,"EDIT",server_ip,WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL,12,38,570,24,10);
        SendMessageA(dialog_edit,EM_SETLIMITTEXT,31,0);
        control(dialog_window,"STATIC","Code de connexion affiche par le relais :",0,12,70,570,22,0);
        dialog_second=control(dialog_window,"EDIT",access_code,WS_BORDER | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,12,94,570,24,11);
        SendMessageA(dialog_second,EM_SETLIMITTEXT,12,0);
        dialog_remember=control(dialog_window,"BUTTON","Memoriser l'acces sur ce PC",WS_TABSTOP | BS_AUTOCHECKBOX,12,130,570,24,13);
        SendMessageA(dialog_remember,BM_SETCHECK,remember_access ? BST_CHECKED:BST_UNCHECKED,0);
    } else if(kind==ID_MODEL || kind==ID_EFFORT) {
        control(dialog_window,"STATIC",kind==ID_EFFORT ? "Reasoning effort" : "Modeles fournis par Codex. Ce choix sera memorise pour ce chat.",0,12,12,570,38,0);
        dialog_edit=control(dialog_window,"COMBOBOX","",WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,12,55,570,250,10);
        if(kind==ID_MODEL) fill_models(dialog_edit,initial);
        p=kind==ID_MODEL ? "" : snapshot.efforts;
        if(kind==ID_EFFORT) {
            SendMessageA(dialog_edit,CB_ADDSTRING,0,(LPARAM)tr("Model default"));
            if(!*initial) SendMessageA(dialog_edit,CB_SETCURSEL,0,0);
        }
        while(*p) {
            i=0; while(*p && *p!='\n' && i<127) item[i++]=*p++;
            item[i]=0; if(*p=='\n') p++;
            result=(int)SendMessageA(dialog_edit,CB_ADDSTRING,0,(LPARAM)item);
            if(!lstrcmpA(item,initial)) SendMessageA(dialog_edit,CB_SETCURSEL,result,0);
        }
    } else if(kind==ID_RENAME || kind==ID_DELETE) {
        control(dialog_window,"STATIC",kind==ID_DELETE ? "Conversation to delete:":"Conversation a renommer :",0,12,12,570,22,0);
        dialog_chats=control(dialog_window,"COMBOBOX","",WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,12,38,570,180,12);
        for(i=0;i<(int)snapshot.count;i++) {
            SendMessageA(dialog_chats,CB_ADDSTRING,0,(LPARAM)snapshot.chats[i].title);
            if(!lstrcmpA(snapshot.chats[i].id,active_id)) SendMessageA(dialog_chats,CB_SETCURSEL,i,0);
        }
        if(kind==ID_RENAME) {
        control(dialog_window,"STATIC","Nouveau titre :",0,12,78,570,22,0);
        dialog_edit=control(dialog_window,"EDIT",initial,WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL,12,105,570,24,10);
        SendMessageA(dialog_edit,EM_SETLIMITTEXT,80,0);
        } else dialog_edit=dialog_chats;
    } else if(kind==ID_CONTEXT) {
        control(dialog_window,"STATIC","Colle ou charge une synthese, puis relis-la. Enregistrer la prepare pour le prochain message. Aucun envoi IA maintenant. Vider puis enregistrer annule l'ajout.",0,12,12,575,46,0);
        dialog_edit=control(dialog_window,"EDIT",initial,WS_BORDER | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,12,62,575,260,10);
        SendMessageA(dialog_edit,EM_SETLIMITTEXT,16000,0);
        control(dialog_window,"BUTTON","Charger un .txt...",WS_TABSTOP,12,335,160,28,3);
    } else {
        control(dialog_window,"STATIC",kind==ID_FIND ? "Texte a rechercher" : "Titre (80 caracteres maximum) :",0,12,12,570,22,0);
        dialog_edit=control(dialog_window,"EDIT",initial,WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL,12,45,570,24,10);
        SendMessageA(dialog_edit,EM_SETLIMITTEXT,80,0);
    }
    control(dialog_window,"BUTTON",kind==ID_CONNECT ? "Connecter" : kind==ID_DELETE ? "&Delete...":kind==ID_FIND ? "Rechercher":"Enregistrer",WS_TABSTOP | BS_DEFPUSHBUTTON,350,height-75,115,28,IDOK);
    control(dialog_window,"BUTTON","Annuler",WS_TABSTOP,475,height-75,112,28,IDCANCEL);
    fit_dialog(dialog_window); EnableWindow(parent,FALSE); ShowWindow(dialog_window,SW_SHOW); SetFocus(dialog_edit);
    result=1;
    while(!dialog_done && (result=GetMessageA(&msg,NULL,0,0))>0) {
        if(!dialog_key(dialog_window,&msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    }
    EnableWindow(parent,TRUE); DestroyWindow(dialog_window); dialog_window=NULL;
    SetActiveWindow(parent); modal=0;
    if(result<=0) { PostQuitMessage(result==0 ? (int)msg.wParam : 1); return 0; }
    if(dialog_result) {
        if(kind==ID_CONNECT) { lstrcpyA(server_ip,dialog_value); lstrcpyA(access_code,dialog_extra); save_preferences(); }
        else lstrcpyA(setting_value,dialog_value);
    }
    return dialog_result;
}

static void start_request(HWND window, char operation)
{
    DWORD thread_id;
    int selection;
    static char argument[16400];
    char number[30];
    if(busy && action=='P' && !modal && !closing && strchr("BTHZ",operation)) {
        pending_nav=operation; return;
    }
    if(busy || modal || closing) return;
    if(search_window && operation!='W' && operation!='o' && operation!='P') close_search();
    if(operation=='E') InterlockedExchange(&cancel_transfer,0);
    request_top=operation=='H';
    if(operation=='L') connection_requested=1;
    if(operation!='L' && operation!='Q' && !loaded) return;
    if(running && operation!='P' && operation!='I' && operation!='O' && operation!='B' && operation!='T' && operation!='Z' && operation!='H') return;
    if(operation=='A' && (!active_id[0] || blocked || running)) return;
    if(GetACP()!=1252) { MessageBoxA(window,"Cette version exige une page de codes Windows 1252.","RetroPrompt",MB_OK); return; }
    if(lstrlenA(access_code)!=12) {
        if(!settings_dialog(window,ID_CONNECT,"")) return;
        operation='L';
    }
    if(!save_draft(window)) return;
    argument[0]=0; lstrcpyA(request_id,active_id);
    if(operation=='L') wsprintfA(argument,"%s\n%s",active_id,language_codes[ui_language]);
    if(operation=='H' || operation=='B' || operation=='T' || operation=='O') animate_step(1);
    if(operation=='A') {
        GetWindowTextA(input_box,request_text,sizeof(request_text));
        if(!has_text(request_text) && !image_path[0]) return;
        lstrcpyA(argument,active_id); lstrcatA(argument,"\n"); lstrcatA(argument,request_text);
        follow_latest=1;
    } else if(operation=='E') {
        wsprintfA(argument,"%s\n%s",active_id,asset_key);
    } else if(operation=='W') {
        wsprintfA(argument,"%s\n%d\n%s",find_scope,find_offset,find_query);
    } else if(operation=='U' || operation=='o') {
        lstrcpyA(argument,open_result);
    } else if(operation=='t') {
        wsprintfA(argument,"%s:%s\n",active_id,language_codes[ui_language]);
        lstrcatA(argument,setting_value);
    } else if(strchr("psh",operation)) {
        lstrcpyA(argument,active_id); lstrcatA(argument,"\n"); lstrcatA(argument,setting_value);
    } else if(operation=='F') { lstrcpyA(argument,setting_value);
    } else if(operation=='N' || operation=='R' || operation=='M' || operation=='C' || operation=='K' || operation=='G') {
        if(operation!='N') { lstrcpyA(argument,operation=='R' ? rename_id:active_id); lstrcatA(argument,"\n"); }
        lstrcatA(argument,setting_value);
    } else if(operation=='O') {
        selection=(int)SendMessageA(chats_box,CB_GETCURSEL,0,0);
        if(selection<0 || selection>=(int)chat_count) return;
        lstrcpyA(request_id,chat_ids[selection]);
        lstrcpyA(argument,request_id); lstrcatA(argument,"\n-1"); follow_latest=1;
    } else if(operation=='P' || operation=='B' || operation=='T' || operation=='Z' || operation=='H') {
        if(!active_id[0]) return;
        if(operation!='P') follow_latest=operation=='Z';
        if(operation=='H') lstrcpyA(number,"\n0");
        else if(follow_latest) lstrcpyA(number,"\n-1");
        else wsprintfA(number,"\n%lu",operation=='B' ? current_page-1 : operation=='T' ? current_page+1 : current_page);
        lstrcpyA(argument,active_id); lstrcatA(argument,number);
        if(operation!='P') operation='O';
    } else if(operation=='D' || operation=='X' || operation=='Y' || operation=='I') {
        if(!active_id[0]) return;
        lstrcpyA(argument,active_id);
        if(operation=='D') {
            if(!settings_dialog(window,ID_DELETE,"")) return;
            lstrcpyA(argument,rename_id);
        }
        if(operation=='D' && confirm_delete && MessageBoxA(window,"Placer le chat dans la corbeille locale ? Aucun historique Codex ne sera efface.","RetroPrompt",MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2)!=IDYES) return;
        if(operation=='X' && !clipboard_pending && !choose_export(window)) return;
        if(operation=='Y' && !clipboard_pending && !choose_save(window,"Enregistrer la derniere reponse")) return;
        if(operation=='X' || operation=='Y') lstrcatA(argument,export_rtf ? "\nR":"\nT");
    }
    if((operation=='L' || operation=='N' || operation=='D' ||
        (operation=='O' && lstrcmpA(active_id,request_id))) && !confirm_draft(window)) return;
    lstrcpyA(payload,access_code); lstrcatA(payload,"\n"); lstrcatA(payload,argument);
    action=operation; wait_ms=automatic_request ? 5000UL:WAIT_MS; auth_failed=0;
    if(operation=='L' && !connected) SetWindowTextA(connection_box,"Reconnecting...");
    busy=1; reply_ok=0; network_ok=0; reply_text[0]=0;
    update_controls();
    if(operation!='P') SetWindowTextA(status_box,operation=='A' ? "Preparation de l'envoi..." : operation=='I' ? "Arret demande..." : "Operation en cours...");
    worker_handle=CreateThread(NULL,0,network_worker,window,0,&thread_id);
    if(!worker_handle) { lstrcpyA(reply_text,"Impossible de demarrer la connexion. Aucun envoi."); SendMessageA(window,WM_NETWORK_DONE,0,0); }
}

#include "conversation_ui.h"
static void browse_results(HWND window)
{
    HMENU menu;
    POINT pt;
    char short_name[85],*names[40],labels[200],*ids[40],*pages[40],*title,*p,*end;
    int count=0,choice,more=result_data[0]=='1';
    if(!strncmp(find_scope,"hits:",5)) { read_occurrence(window); return; }
    p=strchr(result_data,'\n');
    if(!p || !*++p) { MessageBoxA(window,"Aucun resultat.","RetroPrompt",MB_OK); return; }
    menu=CreatePopupMenu();
    while(*p && count<40) {
        ids[count]=p; p=strchr(p,'\t'); if(!p) break; *p++=0;
        pages[count]=p; p=strchr(p,'\t'); if(!p) break; *p++=0;
        title=p; end=strchr(p,'\n'); if(end) *end=0;
        if(strlen(ids[count])!=32 || !valid_id((unsigned char*)ids[count]) || strlen(pages[count])>10) break;
        names[count]=title;
        if(!strncmp(find_scope,"files:",6)) {
            lstrcpynA(short_name,title,sizeof(short_name));
            wsprintfA(labels,tr("%s (%lu octets) - PNG copy"),short_name,strtoul(pages[count],NULL,10));
            AppendMenuA(menu,MF_STRING,count+1,labels);
        } else AppendMenuA(menu,MF_STRING,count+1,title); count++;
        if(!end) break;
        p=end+1;
    }
    if(more) AppendMenuA(menu,MF_STRING,100,"Suite...");
    GetCursorPos(&pt); modal=1;
    choice=(count==1 && !more && !strcmp(find_scope,"chats")) ? 1:TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,NULL);
    modal=0; DestroyMenu(menu);
    if(choice==100) { find_offset+=40; start_request(window,'W'); }
    if(choice<1 || choice>count) return;
    if(!strncmp(find_scope,"files:",6)) { save_asset(window,ids[choice-1],names[choice-1]); return; }
    if(!strcmp(find_scope,"chats")) { open_search(window,ids[choice-1]); return; }
    if(!strcmp(find_scope,"search")) {
        wsprintfA(open_result,"%s\n%s",ids[choice-1],pages[choice-1]);
        follow_latest=0; start_request(window,'o');
    } else if(MessageBoxA(window,"Restaurer cette conversation ?","RetroPrompt",MB_YESNO)==IDYES) {
        lstrcpyA(open_result,ids[choice-1]); start_request(window,'U');
    }
}
static void run_text_tool(HWND window,int id)
{
    static char selection[15001];
    CHARRANGE range;
    HMENU menu;
    POINT pt;
    int i,lang=0;
    if(!active_id[0] || busy || running) return;
    selection[0]=0;
    if(id==ID_TRANSLATE_SEL) {
        SendMessageA(output_box,EM_EXGETSEL,0,(LPARAM)&range);
        if(range.cpMax<=range.cpMin || range.cpMax-range.cpMin>15000) {
            MessageBoxA(window,"Selectionner entre 1 et 15000 caracteres.","RetroPrompt",MB_OK); return;
        }
        SendMessageA(output_box,EM_GETSELTEXT,0,(LPARAM)selection);
    }
    if(id!=ID_SUMMARY) {
        menu=CreatePopupMenu();
        for(i=0;i<6;i++) AppendMenuA(menu,MF_STRING,i+1,language_names[i]);
        GetCursorPos(&pt); modal=1;
        lang=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,NULL)-1;
        modal=0; DestroyMenu(menu);
        if(lang<0 || lang>5) return;
    }
    modal=1;
    i=MessageBoxA(window,"Utiliser le quota Codex ? Une traduction longue utilise plusieurs appels. Le resultat sera dans un nouveau chat.","RetroPrompt",MB_YESNO|MB_DEFBUTTON2);
    modal=0;
    if(i!=IDYES) return;
    wsprintfA(setting_value,"%s\n%s\n",id==ID_SUMMARY ? "summary" : id==ID_TRANSLATE_SEL ? "selection":"translation",
              id==ID_SUMMARY ? snapshot.language:language_codes[lang]);
    lstrcatA(setting_value,selection);
    follow_latest=1; start_request(window,'h');
}
static HMENU create_menu(void)
{
    HMENU menu,sub,language,speeds; int i;
    menu=CreateMenu(); sub=CreatePopupMenu();
    AppendMenuA(sub,MF_STRING,ID_NEW,"&Nouveau chat...");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL);
    AppendMenuA(sub,MF_STRING,ID_SAVE,"&Enregistrer la conversation...");
    AppendMenuA(sub,MF_STRING,ID_FILES,"Images de ce chat...");
    AppendMenuA(sub,MF_STRING,ID_EXPORT_ZIP,"Exporter avec les images...");
    AppendMenuA(sub,MF_STRING,ID_BACKUP_LOCAL,"Sauvegarder le client...");
    AppendMenuA(sub,MF_STRING,ID_RESTORE_LOCAL,"Restaurer le client...");
    AppendMenuA(sub,MF_STRING,ID_SAVE_REPLY,"Enregistrer la derniere reponse");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL); AppendMenuA(sub,MF_STRING,ID_EXIT,"&Quitter");
    AppendMenuA(menu,MF_POPUP,(UINT)sub,"&Fichier");
    sub=CreatePopupMenu(); AppendMenuA(sub,MF_STRING,ID_UNDO,"Undo"); AppendMenuA(sub,MF_STRING,ID_REDO,"Redo");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL); AppendMenuA(sub,MF_STRING,ID_CUT,"Couper"); AppendMenuA(sub,MF_STRING,ID_SELCOPY,"Copier"); AppendMenuA(sub,MF_STRING,ID_PASTE,"Coller"); AppendMenuA(sub,MF_STRING,ID_SELECTALL,"Tout selectionner");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL); AppendMenuA(sub,MF_STRING,ID_COPY,"&Copier la derniere reponse"); AppendMenuA(sub,MF_STRING,ID_COPY_ALL,"Copy entire conversation");
    AppendMenuA(menu,MF_POPUP,(UINT)sub,"&Edit");
    sub=CreatePopupMenu(); AppendMenuA(sub,MF_STRING,ID_OPEN,"Open chat..."); AppendMenuA(sub,MF_STRING,ID_RENAME,"&Renommer..."); AppendMenuA(sub,MF_STRING,ID_DELETE,"&Supprimer...");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL); AppendMenuA(sub,MF_STRING,ID_REFRESH_MODELS,"Refresh models"); AppendMenuA(sub,MF_STRING,ID_EFFORT,"Reasoning effort"); AppendMenuA(sub,MF_STRING,ID_MODEL,"&Modele de ce chat..."); AppendMenuA(sub,MF_STRING,ID_CONTEXT,"&Synthese de contexte...");
    language=CreatePopupMenu(); for(i=0;i<6;i++) AppendMenuA(language,MF_STRING,ID_CHAT_BASE+i,language_names[i]); AppendMenuA(sub,MF_POPUP,(UINT)language,"Langue de ce chat");
    language=CreatePopupMenu(); for(i=0;i<6;i++) AppendMenuA(language,MF_STRING,260+i,language_names[i]); AppendMenuA(sub,MF_POPUP,(UINT)language,"Reply language for all existing chats");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL); AppendMenuA(sub,MF_STRING,ID_ATTACH,"Joindre une image..."); AppendMenuA(sub,MF_STRING,ID_REMOVE,"Gerer les images");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL);
    AppendMenuA(sub,MF_STRING,ID_FIND,"Rechercher...\tCtrl+F");
    AppendMenuA(sub,MF_STRING,ID_PIN,"Epingler / desepingler");
    AppendMenuA(sub,MF_STRING,ID_ARCHIVE,"Archiver ce chat");
    AppendMenuA(sub,MF_STRING,ID_ARCHIVES,"Archives...");
    AppendMenuA(sub,MF_STRING,ID_TRASH,"Corbeille...");
    AppendMenuA(sub,MF_STRING,ID_SUMMARY,"Generer une synthese...");
    AppendMenuA(sub,MF_STRING,ID_FROM_SUMMARY,"Nouveau chat depuis la derniere reponse...");
    AppendMenuA(sub,MF_STRING,ID_TRANSLATE,"Traduire la conversation...");
    AppendMenuA(menu,MF_POPUP,(UINT)sub,"&Conversation");
    sub=CreatePopupMenu(); AppendMenuA(sub,MF_STRING,ID_STYLE_USER,"Police de mes messages..."); AppendMenuA(sub,MF_STRING,ID_STYLE_AGENT,"Police des reponses..."); AppendMenuA(sub,MF_STRING,ID_INPUT_STYLE,"Input font..."); AppendMenuA(sub,MF_STRING,ID_BACKGROUND,"Background color..."); AppendMenuA(sub,MF_STRING,ID_STYLE_RESET,"Retablir les valeurs par defaut");
    speeds=CreatePopupMenu(); AppendMenuA(speeds,MF_STRING,ID_SPEED0,"Instantane"); AppendMenuA(speeds,MF_STRING,ID_SPEED0+1,"Lent (20 car./s)"); AppendMenuA(speeds,MF_STRING,ID_SPEED0+2,"Normal (40 car./s)"); AppendMenuA(speeds,MF_STRING,ID_SPEED0+3,"Rapide (80 car./s)"); AppendMenuA(sub,MF_POPUP,(UINT)speeds,"Vitesse d'affichage");
    AppendMenuA(sub,MF_STRING,ID_INSTANT,"Afficher immediatement"); AppendMenuA(sub,MF_STRING,ID_QUOTAVIEW,"Afficher le &quota");
    AppendMenuA(sub,MF_SEPARATOR,0,NULL); AppendMenuA(sub,MF_STRING,ID_FIRST,"First page"); AppendMenuA(sub,MF_STRING,ID_PREV,"Previous messages"); AppendMenuA(sub,MF_STRING,ID_NEXT,"Next messages"); AppendMenuA(sub,MF_STRING,ID_LATEST,"Revenir en Bas");
    AppendMenuA(menu,MF_POPUP,(UINT)sub,"&Affichage");
    sub=CreatePopupMenu(); AppendMenuA(sub,MF_STRING,ID_QUOTA,"Actualiser le &quota"); AppendMenuA(sub,MF_STRING,ID_LOAD,"Check connection / reload chats"); AppendMenuA(sub,MF_STRING,ID_DIAG,"Diagnostics"); AppendMenuA(menu,MF_POPUP,(UINT)sub,"&Tools");
    sub=CreatePopupMenu(); AppendMenuA(sub,MF_STRING,ID_PREFS,"Preferences..."); AppendMenuA(sub,MF_STRING,ID_CONNECT,"&Connexion..."); AppendMenuA(sub,MF_STRING,ID_FORGET,"Oublier l'acces memorise");
    language=CreatePopupMenu(); for(i=0;i<6;i++) AppendMenuA(language,MF_STRING,ID_UI_BASE+i,language_names[i]); AppendMenuA(sub,MF_POPUP,(UINT)language,"Langue de l'interface"); AppendMenuA(menu,MF_POPUP,(UINT)sub,"&Param\350tres");
    sub=CreatePopupMenu(); AppendMenuA(sub,MF_STRING,ID_GUIDE,"Getting started / troubleshooting"); AppendMenuA(sub,MF_STRING,ID_HELP,"&Raccourcis"); AppendMenuA(sub,MF_STRING,ID_ABOUT,"A &propos"); AppendMenuA(menu,MF_POPUP,(UINT)sub,"&Aide");
    return menu;
}
static void layout(HWND window)
{
    RECT rect; int width,height,extra,nav;
    GetClientRect(window,&rect); width=rect.right; height=rect.bottom; extra=quota_visible ? 70:0;
    if(width<600 || height<360) return;
    nav=height-270-extra;
    if(nav<148) nav=148;
    MoveWindow(chats_box,12,10,width-200,230,FALSE); MoveWindow(connection_box,width-180,14,168,20,FALSE);
    MoveWindow(model_box,12,42,110,22,FALSE);
    MoveWindow(pick_model,125,38,width-137,220,FALSE);
    MoveWindow(effort_label,12,71,110,22,FALSE);
    MoveWindow(pick_effort,125,67,width-137,165,FALSE);
    MoveWindow(output_box,12,99,width-24,nav-107,FALSE);
    MoveWindow(first_button,12,nav,85,26,FALSE); MoveWindow(prev_button,103,nav,96,26,FALSE); MoveWindow(next_button,205,nav,96,26,FALSE);
    MoveWindow(page_box,310,nav+5,width-448,20,FALSE); MoveWindow(latest_button,width-134,nav,122,26,FALSE);
    MoveWindow(attach_button,12,nav+33,160,28,FALSE); MoveWindow(GetDlgItem(window,ID_REMOVE),180,nav+33,125,28,FALSE); MoveWindow(image_label,315,nav+37,width-327,24,FALSE);
    MoveWindow(input_box,12,nav+63,width-24,height-139-extra-nav,FALSE);
    MoveWindow(test_button,12,height-74-extra,151,28,FALSE); MoveWindow(stop_button,169,height-74-extra,90,28,FALSE); MoveWindow(instant_button,265,height-74-extra,160,28,FALSE);
    MoveWindow(status_box,12,height-35-extra,width-24,25,FALSE); MoveWindow(quota_box,12,height-74,width-24,70,FALSE);
    ShowWindow(quota_box,quota_visible ? SW_SHOW:SW_HIDE);
    RedrawWindow(window,NULL,NULL,RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
}
#include "preferences_dialog.h"

static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    int id,i;
    char title[81];
    HWND focus;
    switch(message) {
    case WM_NOTIFY:
        if(((NMHDR *)lp)->hwndFrom==output_box && ((NMHDR *)lp)->code==EN_LINK && ((ENLINK *)lp)->msg==WM_LBUTTONUP) {
            link_menu(window,(ENLINK *)lp); return 1;
        }
        break;
    case WM_CTLCOLORSTATIC:
        if((HWND)lp==image_label && image_path[0]) {
            COLORREF bg=GetSysColor(COLOR_BTNFACE);
            SetTextColor((HDC)wp,GetGValue(bg)<100 ? RGB(115,255,140):RGB(0,95,24));
            SetBkColor((HDC)wp,bg);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    case WM_MEASUREITEM:
        if(((MEASUREITEMSTRUCT *)lp)->CtlID==ID_CHATS) {
            ((MEASUREITEMSTRUCT *)lp)->itemHeight=21; return TRUE;
        }
        break;
    case WM_DRAWITEM:
        if(((DRAWITEMSTRUCT *)lp)->CtlID==ID_CHATS) {
            DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT *)lp;
            RECT r=d->rcItem;
            int selected=(d->itemState & ODS_SELECTED)!=0;
            FillRect(d->hDC,&r,GetSysColorBrush(selected ? COLOR_HIGHLIGHT:COLOR_WINDOW));
            if(d->itemID<chat_count) {
                COLORREF ink=GetSysColor(selected ? COLOR_HIGHLIGHTTEXT:COLOR_WINDOWTEXT);
                if(chat_pins[d->itemID]) {
                    HPEN pen=CreatePen(PS_SOLID,2,ink);
                    HGDIOBJ old=SelectObject(d->hDC,pen);
                    int mid=(r.top+r.bottom)/2;
                    MoveToEx(d->hDC,r.left+3,mid,NULL); LineTo(d->hDC,r.left+6,mid+3); LineTo(d->hDC,r.left+12,mid-4);
                    SelectObject(d->hDC,old); DeleteObject(pen);
                }
                r.left+=16; SetTextColor(d->hDC,ink); SetBkMode(d->hDC,TRANSPARENT);
                DrawTextA(d->hDC,chat_titles[d->itemID],-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
            }
            if(d->itemState & ODS_FOCUS) DrawFocusRect(d->hDC,&d->rcItem);
            return TRUE;
        }
        break;
    case WM_CREATE:
        main_menu=create_menu(); SetMenu(window,main_menu);
        chats_box=control(window,"COMBOBOX","",WS_TABSTOP | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL,12,10,450,230,ID_CHATS);
        first_button=control(window,"BUTTON","First page",WS_TABSTOP,12,10,80,24,ID_FIRST);
        connection_box=control(window,"STATIC","Disconnected",0,500,10,180,22,0);
        prev_button=control(window,"BUTTON","Previous messages",WS_TABSTOP,500,10,30,24,ID_PREV);
        next_button=control(window,"BUTTON","Next messages",WS_TABSTOP,540,10,30,24,ID_NEXT);
        page_box=control(window,"STATIC","0 / 0",0,580,14,100,20,ID_PAGE);
        model_box=control(window,"STATIC","Modele",0,12,40,650,22,0);
        pick_model=control(window,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,0,0,100,200,ID_PICK_MODEL);
        effort_label=control(window,"STATIC","Reasoning effort",0,0,0,110,22,0);
        pick_effort=control(window,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,0,0,100,160,ID_PICK_EFFORT);
        output_box=control(window,"RichEdit20A","Bienvenue dans RetroPrompt 1.0. Menu Parametres > Connexion pour commencer.",
            WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | ES_NOHIDESEL | WS_TABSTOP,12,66,650,200,ID_OUTPUT);
        input_box=control(window,"RichEdit20A","",WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_TABSTOP,12,300,650,76,ID_INPUT);
        target_box=CreateWindowExA(0,"RichEdit20A","",WS_CHILD | ES_MULTILINE,0,0,650,200,window,NULL,app_instance,NULL);
        attach_button=control(window,"BUTTON","Joindre une image...",WS_TABSTOP,12,270,160,28,ID_ATTACH);
        control(window,"BUTTON","Gerer les images",WS_TABSTOP,180,270,125,28,ID_REMOVE);
        image_label=control(window,"STATIC","Aucune image jointe",0,315,274,330,22,0);
        instant_button=control(window,"BUTTON","Afficher immediatement",WS_TABSTOP,300,385,170,28,ID_INSTANT);
        EnableWindow(instant_button,FALSE);
        old_input_proc=(WNDPROC)SetWindowLongA(input_box,GWL_WNDPROC,(LONG)input_proc);
        old_output_proc=(WNDPROC)SetWindowLongA(output_box,GWL_WNDPROC,(LONG)output_proc);
        test_button=control(window,"BUTTON","Envoyer \340 RetroPrompt",WS_TABSTOP,12,385,175,28,ID_TEST);
        stop_button=control(window,"BUTTON","Arr\352ter",WS_TABSTOP,197,385,90,28,ID_STOP);
        latest_button=control(window,"BUTTON","Revenir en Bas",WS_TABSTOP,490,385,170,28,ID_LATEST);
        status_box=control(window,"STATIC","Parametres > Connexion : adresse et code du relais Windows 11.",0,12,420,650,24,106);
        quota_box=control(window,"STATIC","Quota indisponible : connexion requise.",0,12,450,650,70,107);
        if(!target_box || !chats_box || !output_box || !input_box || !test_button || !stop_button || !latest_button || !status_box || !quota_box) return -1;
        SendMessageA(input_box,EM_SETLIMITTEXT,4095,0);
        SendMessageA(input_box,EM_SETEVENTMASK,0,ENM_CHANGE);
        SendMessageA(output_box,EM_AUTOURLDETECT,TRUE,0);
        SendMessageA(output_box,EM_SETEVENTMASK,0,SendMessageA(output_box,EM_GETEVENTMASK,0,0)|ENM_LINK);
        SendMessageA(output_box,EM_EXLIMITTEXT,0,200000); SendMessageA(target_box,EM_EXLIMITTEXT,0,200000);
        change_font(window); update_controls(); SetTimer(window,1,300,NULL); SetTimer(window,2,50,NULL);
        SetTimer(window,3,1000,NULL); SetTimer(window,4,1000,NULL);
        PostMessageA(window,WM_COMMAND,ID_AUTOSTART,0);
        return 0;
    case WM_SIZE: if(wp!=SIZE_MINIMIZED) layout(window); return 0;
    case WM_EXITSIZEMOVE: layout(window); return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x=630;
        ((MINMAXINFO *)lp)->ptMinTrackSize.y=435; return 0;
    case WM_SETFOCUS: if(input_box && !running) SetFocus(input_box); return 0;
    case WM_ENTERMENULOOP: menu_active=1; return 0;
    case WM_EXITMENULOOP: menu_active=0; if(network_deferred) { network_deferred=0; PostMessageA(window,WM_NETWORK_DONE,0,0); } else update_controls(); return 0;
    case WM_TIMER:
        if(closing) {
            if(!worker_handle || WaitForSingleObject(worker_handle,0)==WAIT_OBJECT_0) {
                if(worker_handle) { CloseHandle(worker_handle); worker_handle=NULL; }
                DestroyWindow(window);
            }
            return 0;
        }
        if(wp==3 && !modal && !(busy && action=='A')) save_draft(window);
        if(wp==4 && !busy && !modal && !menu_active && !auth_failed && server_ip[0] && access_code[0]) {
            if((!connected && connection_requested && auto_reconnect && remember_access && (LONG)(GetTickCount()-next_reconnect)>=0) || (connected && !running && GetTickCount()-last_contact>10000UL)) {
                automatic_request=1; start_request(window,connected ? 'P':'L');
                if(!busy) automatic_request=0;
            }
        }
        if(wp==1 && running && connected && !busy && !modal && !menu_active) start_request(window,'P');
        if(wp==2 && animating && !modal && !menu_active) animate_step(0);
        return 0;
    case WM_COMMAND:
        id=LOWORD(wp);
        if((id==ID_CHATS || id==ID_PICK_MODEL || id==ID_PICK_EFFORT) && HIWORD(wp)==CBN_DROPDOWN) { menu_active=1; return 0; }
        if((id==ID_CHATS || id==ID_PICK_MODEL || id==ID_PICK_EFFORT) && HIWORD(wp)==CBN_CLOSEUP) {
            menu_active=0;
            if(network_deferred) { network_deferred=0; PostMessageA(window,WM_NETWORK_DONE,0,0); }
            return 0;
        }
        if(id==ID_INPUT && HIWORD(wp)==EN_CHANGE && !draft_loading) { draft_dirty=1; return 0; }

        if(id==ID_CHATS && HIWORD(wp)==CBN_SELCHANGE && !busy && !running) {
            start_request(window,'O');
            for(i=0;i<(int)chat_count;i++) if(!lstrcmpA(active_id,chat_ids[i])) SendMessageA(chats_box,CB_SETCURSEL,i,0);
            return 0;
        }
        if((id==ID_PICK_MODEL || id==ID_PICK_EFFORT) && HIWORD(wp)==CBN_SELCHANGE) {
            int row,off,n;
            const char *value;
            if(busy || running || !loaded) { sync_pickers(); return 0; }
            setting_value[0]=0;
            if(id==ID_PICK_MODEL) { selected_model(pick_model,setting_value); if(!setting_value[0]) return 0; }
            else {
                row=SendMessageA(pick_effort,CB_GETCURSEL,0,0);
                if(row>0) {
                    off=SendMessageA(pick_effort,CB_GETITEMDATA,row,0);
                    if(off<0 || off>=lstrlenA(snapshot.efforts)) return 0;
                    value=snapshot.efforts+off; n=strcspn(value,"\r\n");
                    memcpy(setting_value,value,n); setting_value[n]=0;
                }
            }
            pick_dirty=1;
            start_request(window,id==ID_PICK_MODEL ? 'M':'K');
            if(!busy) sync_pickers();
            return 0;
        }
        if(HIWORD(wp)!=0) break;
        if(id>=ID_SPEED0 && id<=ID_SPEED0+3) { animation_speed=id==ID_SPEED0 ? 0 : 10*(1<<(id-ID_SPEED0)); save_preferences(); if(!animation_speed) animate_step(1); update_controls(); return 0; }
        if(id>=ID_UI_BASE && id<ID_UI_BASE+6) { if(busy || modal) return 0; ui_language=id-ID_UI_BASE; english=ui_language!=0; save_preferences(); refresh_ui(window); return 0; }
        if(id>=ID_CHAT_BASE && id<ID_CHAT_BASE+6) { lstrcpyA(setting_value,language_codes[id-ID_CHAT_BASE]); start_request(window,'G'); return 0; }
        if(id>=260 && id<266) { wsprintfA(setting_value,"%s\nall",language_codes[id-260]); start_request(window,'G'); return 0; }
        switch(id) {
        case ID_AUTOSTART: if(auto_connect && remember_access && server_ip[0]) { automatic_request=1; start_request(window,'L'); if(!busy) automatic_request=0; } return 0;
        case ID_PREFS: if(!busy && !running) preferences_dialog(window); return 0;
        case ID_COPY_ALL: copy_response(window,1); return 0;
        case ID_SAVE_REPLY: start_request(window,'Y'); return 0;
        case ID_FIRST: if(busy && action=='P') { pending_nav='H'; return 0; } if(!busy) { follow_latest=0; if(current_page==0) { SendMessageA(output_box,WM_VSCROLL,SB_TOP,0); } else start_request(window,'H'); } return 0;
        case ID_OPEN: SetFocus(chats_box); SendMessageA(chats_box,CB_SHOWDROPDOWN,TRUE,0); return 0;
        case ID_UNDO: if(IsWindowEnabled(input_box)) SendMessageA(input_box,WM_UNDO,0,0); return 0;
        case ID_REDO: if(IsWindowEnabled(input_box)) SendMessageA(input_box,EM_REDO,0,0); return 0;
        case ID_CUT: if(IsWindowEnabled(input_box)) SendMessageA(input_box,WM_CUT,0,0); return 0;
        case ID_PASTE: if(IsWindowEnabled(input_box)) SendMessageA(input_box,WM_PASTE,0,0); return 0;
        case ID_SELCOPY: focus=GetFocus(); if(focus==input_box || focus==output_box) SendMessageA(focus,WM_COPY,0,0); return 0;
        case ID_SELECTALL: focus=GetFocus(); if(focus!=input_box) focus=output_box; SendMessageA(focus,EM_SETSEL,0,-1); return 0;
        case ID_INPUT_STYLE: choose_style(window,2); change_font(window); return 0;
        case ID_BACKGROUND: if(choose_background(window,&chat_background)) { save_preferences(); if(loaded) present_snapshot(0); } return 0;
        case ID_DIAG: show_diagnostics(window); return 0;
        case ID_GUIDE: MessageBoxA(window,"Open README_FR.txt or README_EN.txt in the application folder. Connection: Settings > Connection. Drafts are saved locally per chat. Never resend an uncertain message without checking the conversation.","RetroPrompt - Help",MB_OK); return 0;
        case ID_STYLE_USER: choose_style(window,0); return 0;
        case ID_STYLE_AGENT: choose_style(window,1); return 0;
        case ID_STYLE_RESET: if(busy) return 0; default_styles(); input_background=chat_background=RGB(255,255,255); change_font(window); save_preferences(); if(loaded) present_snapshot(0); return 0;
        case ID_FORGET: remember_access=0; save_preferences(); MessageBoxA(window,english ? "Saved access removed. The current connection remains active.":"Acces memorise efface. La connexion actuelle reste active.","RetroPrompt",MB_OK); return 0;
        case ID_ATTACH: attach_image(window); draft_dirty=1; save_draft(window); return 0;
        case ID_REMOVE: manage_images(window); return 0;
        case ID_INSTANT: animate_step(1); return 0;
        case ID_CONNECT:
            if(!busy && !running && save_draft(window) && settings_dialog(window,ID_CONNECT,"")) { active_id[0]=0; loaded=0; start_request(window,'L'); } return 0;
        case ID_LOAD: follow_latest=1; start_request(window,'L'); return 0;
        case ID_QUOTA: start_request(window,'Q'); return 0;
        case ID_NEW:
            if(!busy && !running && loaded && settings_dialog(window,ID_NEW,tr("Nouvelle conversation"))) { follow_latest=1; start_request(window,'N'); } return 0;
        case ID_RENAME:
            GetWindowTextA(chats_box,title,sizeof(title));
            if(!busy && !running && loaded && settings_dialog(window,ID_RENAME,title)) start_request(window,'R');
            return 0;
        case ID_FILES:
            if(!busy && !running && active_id[0]) {
                close_search(); wsprintfA(find_scope,"files:%s",active_id); find_offset=0; find_query[0]=0; start_request(window,'W');
            }
            return 0;
        case ID_EXPORT_ZIP:
            if(!busy && !running && active_id[0]) save_asset(window,"zip","RetroPrompt.zip");
            return 0;
        case ID_BACKUP_LOCAL: case ID_RESTORE_LOCAL:
            modal=1; local_snapshot(window,id==ID_RESTORE_LOCAL); modal=0; return 0;
        case ID_FIND: case ID_ARCHIVES: case ID_TRASH:
            if(busy || running || !loaded) return 0;
            close_search(); find_query[0]=0; find_offset=0;
            lstrcpyA(find_scope,id==ID_FIND ? "chats": id==ID_ARCHIVES ? "archive":"trash");
            if(id==ID_FIND) {
                if(!settings_dialog(window,ID_FIND,"")) return 0;
                lstrcpynA(find_query,setting_value,sizeof(find_query));
            }
            start_request(window,'W'); return 0;
        case ID_PIN: case ID_ARCHIVE:
            if(busy || running || !active_id[0]) return 0;
            setting_value[0]=0; start_request(window,id==ID_PIN ? 'p':'s'); return 0;
        case ID_SUMMARY: case ID_TRANSLATE: case ID_TRANSLATE_SEL:
            run_text_tool(window,id); return 0;
        case ID_FROM_SUMMARY:
            if(busy || running || !last_reply[0]) return 0;
            if(settings_dialog(window,ID_CONTEXT,last_reply)) start_request(window,'t');
            return 0;
        case ID_REFRESH_MODELS: start_request(window,'J'); return 0;
        case ID_EFFORT: case ID_MODEL:
            focus=id==ID_MODEL ? pick_model:pick_effort;
            if(IsWindowEnabled(focus)) { SetFocus(focus); SendMessageA(focus,CB_SHOWDROPDOWN,TRUE,0); }
            return 0;
        case ID_CONTEXT:
            if(!busy && !running && loaded && settings_dialog(window,ID_CONTEXT,snapshot.context)) start_request(window,'C');
            return 0;
        case ID_DELETE: start_request(window,'D'); return 0;
        case ID_SAVE: start_request(window,'X'); return 0;
        case ID_COPY: copy_response(window,0); return 0;
        case ID_TEST: start_request(window,'A'); return 0;
        case ID_STOP:
            if(busy && action=='E') { InterlockedExchange(&cancel_transfer,1); return 0; }
            if(busy) { stop_pending=1; SetWindowTextA(status_box,"Arret demande; attente de la confirmation de l'envoi..."); }
            else if(running) start_request(window,'I');
            return 0;
        case ID_PREV: if(current_page>0) start_request(window,'B'); return 0;
        case ID_NEXT: if(current_page+1<page_count) start_request(window,'T'); return 0;
        case ID_LATEST: follow_latest=1; bottom(); if(current_page+1<page_count) start_request(window,'Z'); return 0;
        case ID_QUOTAVIEW:
            quota_visible=!quota_visible;
            CheckMenuItem(main_menu,ID_QUOTAVIEW,MF_BYCOMMAND | (quota_visible ? MF_CHECKED : MF_UNCHECKED)); save_preferences(); layout(window); return 0;
        case ID_HELP: MessageBoxA(window,"Entree : envoyer\r\nMaj+Entree : nouvelle ligne\r\nCtrl+C : copier la selection\r\nClic droit : copier ou enregistrer la selection\r\nRevenir en Bas : reprendre le suivi\r\nAfficher immediatement : terminer l'animation, sans arreter la generation.","RetroPrompt - Shortcuts",MB_OK); return 0;
        case ID_ABOUT: about_dialog(window); return 0;
        case ID_EXIT: SendMessageA(window,WM_CLOSE,0,0); return 0;
        }
        break;
    case WM_UPLOAD_PROGRESS:
        if(action=='E') {
            wsprintfA(title,tr("%u%% / %lu octets"),(unsigned int)wp,(unsigned long)lp);
            SetWindowTextA(status_box,title); return 0;
        }
        wsprintfA(title,tr("Image transfer: %u%%"),(unsigned int)wp); SetWindowTextA(status_box,title); return 0;
    case WM_NETWORK_DONE:
        if(menu_active && !closing) { network_deferred=1; return 0; }
        if(worker_handle) { WaitForSingleObject(worker_handle,INFINITE); CloseHandle(worker_handle); worker_handle=NULL; }
        busy=0;
        if(closing) { DestroyWindow(window); return 0; }
        if(action=='E' && InterlockedCompareExchange(&cancel_transfer,0,0) && !reply_ok) {
            SetWindowTextA(status_box,"Transfert annule."); update_controls(); return 0;
        }
        if(network_ok) { connected=1; last_contact=GetTickCount(); diagnostic_stamp(last_check_stamp); SetWindowTextA(connection_box,"Connected"); }
        else { diagnostic_stamp(last_check_stamp); connected=0; next_reconnect=GetTickCount()+5000UL; SetWindowTextA(connection_box,auth_failed ? "Access denied":auto_reconnect && remember_access ? "Disconnected / retry pending":"Disconnected"); }
        if(action=='W' && reply_ok) { SetWindowTextA(status_box,"Pret."); update_controls(); browse_results(window); return 0; }
        if(network_ok && action!='X' && action!='Y' && action!='E') {
            if(strcmp(snapshot.model,incoming_snapshot.model) || strcmp(snapshot.effort,incoming_snapshot.effort) ||
               strcmp(snapshot.efforts,incoming_snapshot.efforts) || strcmp(snapshot.catalog,incoming_snapshot.catalog) ||
               strcmp(snapshot.catalog_labels,incoming_snapshot.catalog_labels)) pick_dirty=1;
            snapshot=incoming_snapshot;
        }
        if(network_ok && action!='X' && action!='Y' && action!='E') SetWindowTextA(quota_box,quota_text);
        if(reply_ok) {
            if(action=='E') {
                SetWindowTextA(status_box,"Export saved.");
                if(strcmp(asset_key,"zip") && MessageBoxA(window,"Ouvrir l'image enregistree ?","RetroPrompt",MB_YESNO|MB_DEFBUTTON2)==IDYES)
                    if((LONG)ShellExecuteA(window,"open",export_path,NULL,NULL,SW_SHOWNORMAL)<=32) MessageBoxA(window,export_path,"RetroPrompt",MB_OK);
            } else if(action=='Y' || action=='X') {
                if(clipboard_pending) {
                    int whole;
                    whole=clipboard_pending==2; clipboard_pending=0;
                    if(clipboard_file(window)) {
                        if(whole) MessageBoxA(window,"Conversation copied to the clipboard.","RetroPrompt",MB_OK);
                        else if(copied_dialog(window)==2) start_request(window,'Y');
                    } else { MessageBoxA(window,"Impossible de copier la reponse.","RetroPrompt",MB_OK | MB_ICONERROR); DeleteFileA(export_path); }
                } else SetWindowTextA(status_box,"Export saved.");
            }
            else if(action=='Q') SetWindowTextA(status_box,"Quota actualise. Aucun message IA envoye.");
            else {
                if(action=='A') accepted_draft(window);
                if(lstrcmpA(active_id,snapshot.id)) {
                    lstrcpyA(active_id,snapshot.id); restore_draft(window); shown_revision=0xffffffffUL; current_page=0xffffffffUL; animating=0;
                }
                show_snapshot();
                if(action=='o' && search_window) show_occurrence();
                if(request_top) { internal_scroll=1; SendMessageA(output_box,WM_VSCROLL,SB_TOP,0); internal_scroll=0; request_top=0; }
            }
        } else {
            if(action=='A' || action=='N' || action=='D' || action=='R' || action=='P') { loaded=0; running=0; }
            SetWindowTextA(status_box,"Operation non aboutie. Recharge les chats; aucun renvoi automatique.");
            lstrcpyA(last_diagnostic,reply_text); diagnostic_stamp(last_error_stamp);
            if(!automatic_request) MessageBoxA(window,reply_text,"RetroPrompt",MB_OK | MB_ICONINFORMATION);
        }
        if(!reply_ok && pick_dirty) sync_pickers();
        if(!reply_ok && clipboard_pending) { clipboard_pending=0; DeleteFileA(export_path); }
        automatic_request=0; if(!menu_active) update_controls();
        if(pending_nav) {
            char nav=pending_nav; pending_nav=0;
            if(reply_ok && !stop_pending && (nav!='B' || current_page>0) &&
               (nav!='T' || current_page+1<page_count)) start_request(window,nav);
        }
        if(stop_pending) { stop_pending=0; if(running) start_request(window,'I'); }
        if(action=='A' && reply_ok && !modal && !menu_active && GetActiveWindow()==window && (GetFocus()==test_button || GetFocus()==window || GetFocus()==NULL)) SetFocus(input_box);
        return 0;
    case WM_CLOSE:
        if(busy && (action=='P' || action=='L') && !running) {
            if(!confirm_draft(window)) return 0;
            InterlockedExchange(&closing,1);
            ShowWindow(window,SW_HIDE);
            SetTimer(window,5,50,NULL);
            return 0;
        }
        if(busy || running) { MessageBoxA(window,"Arrete la generation puis attends sa confirmation avant de fermer.","RetroPrompt",MB_OK); return 0; }
        if(!confirm_draft(window)) return 0;
        break;
    case WM_DESTROY:
        if(send_font) DeleteObject(send_font);
        if(ui_fonts[0]) DeleteObject(ui_fonts[0]);
        if(ui_fonts[1]) DeleteObject(ui_fonts[1]);
        if(ui_fonts[2]) DeleteObject(ui_fonts[2]);
        KillTimer(window,1); KillTimer(window,2); KillTimer(window,3); KillTimer(window,4); KillTimer(window,5); if(!restored_client) save_preferences(); if(chat_font) DeleteObject(chat_font); PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(window,message,wp,lp);
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR command,int show)
{
    WNDCLASSA wc;
    HWND window;
    HMODULE rich;
    MSG msg;
    int result,width,height;
    (void)previous; (void)command; app_instance=instance;
    InitCommonControls(); load_preferences();
    rich=LoadLibraryA("RICHED20.DLL");
    if(!rich) { MessageBoxA(NULL,"RICHED20.DLL (Rich Edit 2.0) est necessaire pour cette version.","RetroPrompt",MB_OK | MB_ICONERROR); return 1; }
    ZeroMemory(&wc,sizeof(wc)); wc.lpfnWndProc=dialog_proc; wc.hInstance=instance;
    wc.hCursor=LoadCursor(NULL,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    wc.lpszClassName="RetroPromptDialog"; if(!RegisterClassA(&wc)) return 1;
    wc.lpfnWndProc=copy_dialog_proc; wc.lpszClassName="RetroPromptCopy"; if(!RegisterClassA(&wc)) return 1;
    wc.lpfnWndProc=pref_proc; wc.lpszClassName="RetroPromptPreferences"; if(!RegisterClassA(&wc)) return 1;
    wc.lpfnWndProc=search_proc; wc.lpszClassName="RetroPromptSearch"; if(!RegisterClassA(&wc)) return 1;
    wc.lpfnWndProc=window_proc; wc.hIcon=LoadIconA(instance,MAKEINTRESOURCEA(1));
    wc.lpszClassName="RetroPromptNative08"; if(!RegisterClassA(&wc)) return 1;
    width=GetSystemMetrics(SM_CXSCREEN); if(width>850) width=850;
    height=GetSystemMetrics(SM_CYSCREEN)-30; if(height>680) height=680;
    window=CreateWindowExA(0,wc.lpszClassName,"RetroPrompt 1.0",WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,width,height,NULL,NULL,instance,NULL);
    if(!window) { MessageBoxA(NULL,"Impossible de creer la fenetre.","RetroPrompt",MB_OK | MB_ICONERROR); FreeLibrary(rich); return 1; }
    SendMessageA(window,WM_SETICON,ICON_SMALL,(LPARAM)LoadImageA(instance,MAKEINTRESOURCEA(1),IMAGE_ICON,16,16,LR_DEFAULTCOLOR));
    SendMessageA(window,WM_SETICON,ICON_BIG,(LPARAM)wc.hIcon);
    apply_interface_font(window); ShowWindow(window,show); UpdateWindow(window); SetFocus(input_box);
    while((result=GetMessageA(&msg,NULL,0,0))>0) {
        if(search_window && (msg.hwnd==search_window || IsChild(search_window,msg.hwnd))) {
            if(msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE) { close_search(); continue; }
            if(!dialog_key(search_window,&msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
            continue;
        }
        if(!modal && !menu_active && msg.message==WM_KEYDOWN && msg.wParam=='F' && (GetKeyState(VK_CONTROL)&0x8000)) {
            SendMessageA(window,WM_COMMAND,ID_FIND,0); continue;
        }
        if(!modal && !menu_active && msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE) {
            if(!(msg.lParam&0x40000000L) && MessageBoxA(window,"Quitter RetroPrompt ?","RetroPrompt",MB_YESNO|MB_DEFBUTTON2)==IDYES)
                SendMessageA(window,WM_CLOSE,0,0);
            continue;
        }
        if(msg.hwnd==input_box && msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN) {
            if((GetKeyState(VK_SHIFT)&0x8000) || (send_ctrl && !(GetKeyState(VK_CONTROL)&0x8000))) { TranslateMessage(&msg); DispatchMessageA(&msg); }
            else if(!(msg.lParam&0x40000000L)) SendMessageA(window,WM_COMMAND,ID_TEST,0);
            continue;
        }
        if(!dialog_key(window,&msg)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    }
    FreeLibrary(rich);
    return result==-1 ? 1 : (int)msg.wParam;
}
