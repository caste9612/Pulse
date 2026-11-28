// Pulse 2: il NAS. Facoltativo: esiste solo se nelle impostazioni c'è una riga nas_host; senza, niente riga nel pannello, niente
// voce nel menu, nessuna connessione aperta mai. Indirizzo, MAC e comando stanno solo in quel file: qui dentro non ce n'è nessuno.
//
//   nas_name=NAS                  il nome scritto nel pannello (facoltativo)
//   nas_host=<indirizzo o nome>   a chi si chiede se è acceso
//   nas_port=445                  la porta a cui si chiede (facoltativa: 445, le cartelle condivise)
//   nas_mac=AA:BB:CC:DD:EE:FF     per accenderlo (Wake-on-LAN); senza, da qui non si accende
//   nas_broadcast=<indirizzo>     a chi mandare il pacchetto che lo accende (facoltativo: 255.255.255.255)
//   nas_ssh=<nome in ~/.ssh/config>   per spegnerlo, insieme a nas_off; senza, da qui non si spegne
//   nas_off=<comando>             il comando che lo spegne, eseguito là così com'è
//
// Acceso o spento: una connessione alla porta, che deve riuscire entro mezzo secondo. La fa il thread delle letture lente ogni dieci
// secondi, ogni due mentre si aspetta che si accenda o si spenga. Accendere: il pacchetto magico, tre volte. Spegnere: ssh.exe di
// Windows col comando delle impostazioni, senza finestra e senza mai una password (BatchMode); lo spegnimento è riuscito quando il
// NAS smette di rispondere, qualunque cosa dica ssh, che di solito viene buttato fuori a metà.
#include <winsock2.h>
#include <ws2tcpip.h>
#include "app.h"

struct NasConfig { wchar_t name[24]; char host[64], broadcast[64], ssh[64], off[160]; unsigned char mac[6]; bool hasMac; int port; };
static NasConfig g_cfg;
static volatile LONG g_fast;                                                          // si aspetta un cambio: il thread chiede più spesso
// quello che è stato chiesto e non è ancora successo (0 niente, NAS_STARTING, NAS_STOPPING), da quando, e com'è finita l'ultima
// attesa scaduta (0 niente, NAS_START_FAILED, NAS_STOP_FAILED). Solo il thread della finestra li tocca
static int g_pending, g_failed; static ULONGLONG g_since;
enum { START_WAIT_MS = 180000, STOP_WAIT_MS = 60000 };

// ---- le righe delle impostazioni: si prende solo quello che ha la forma giusta ----
static bool Plain(const char* v, const char* extra)                                   // lettere, cifre e i caratteri di extra; non vuoto
{
    if (!*v) return false;
    for (; *v; v++) {
        const char c = *v; bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        for (const char* e = extra; *e && !ok; e++) ok = c == *e;
        if (!ok) return false;
    }
    return true;
}
static int Hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static bool ParseMac(const char* v, unsigned char* mac)                               // sei coppie di cifre esadecimali, separate da : o -
{
    for (int i = 0; i < 6; i++) {
        const int a = Hex(v[0]), b = a < 0 ? -1 : Hex(v[1]); if (b < 0) return false;
        mac[i] = (unsigned char)(a * 16 + b); v += 2;
        if (i < 5) { if (*v != ':' && *v != '-') return false; v++; }
    }
    return !*v;
}
void NasSet(const char* key, const char* v)
{
    const int len = lstrlenA(v);
    if (!lstrcmpA(key, "name")) { wchar_t w[64]; if (MultiByteToWideChar(CP_UTF8, 0, v, -1, w, 64)) lstrcpynW(g_cfg.name, w, 24); }
    else if (!lstrcmpA(key, "host")) { if (len < 64 && Plain(v, ".-")) lstrcpyA(g_cfg.host, v); }
    else if (!lstrcmpA(key, "broadcast")) { if (len < 64 && Plain(v, ".")) lstrcpyA(g_cfg.broadcast, v); }
    else if (!lstrcmpA(key, "mac")) g_cfg.hasMac = ParseMac(v, g_cfg.mac);
    else if (!lstrcmpA(key, "port")) { int p = 0; for (const char* c = v; *c >= '0' && *c <= '9' && p < 100000; c++) p = p * 10 + (*c - '0'); if (p > 0 && p < 65536) g_cfg.port = p; }
    // il nome per ssh non può sembrare un'opzione; il comando viaggia tra virgolette, quindi non ne contiene e non finisce con una barra
    else if (!lstrcmpA(key, "ssh")) { if (len < 64 && *v != '-' && Plain(v, "._@-")) lstrcpyA(g_cfg.ssh, v); }
    else if (!lstrcmpA(key, "off")) {
        bool ok = len > 0 && len < 160 && v[len - 1] != '\\';
        for (const char* c = v; *c && ok; c++) ok = *c != '"' && (unsigned char)*c >= 32;
        if (ok) lstrcpyA(g_cfg.off, v);
    }
}
bool NasConfigured() { return g_cfg.host[0] != 0; }
bool NasCanWake() { return NasConfigured() && g_cfg.hasMac; }
bool NasCanStop() { return NasConfigured() && g_cfg.ssh[0] && g_cfg.off[0]; }
bool NasFast() { return g_fast != 0; }

static bool Sockets()
{
    static bool tried, ok;
    if (!tried) { tried = true; WSADATA d; ok = WSAStartup(MAKEWORD(2, 2), &d) == 0; }
    return ok;
}

// ---- acceso o spento (sul thread delle letture lente: può aspettare) ----
int NasProbe()
{
    if (!NasConfigured() || !Sockets()) return 0;
    char port[8]; wsprintfA(port, "%d", g_cfg.port ? g_cfg.port : 445);
    addrinfo hint = {}; hint.ai_family = AF_INET; hint.ai_socktype = SOCK_STREAM; addrinfo* found = nullptr;
    if (getaddrinfo(g_cfg.host, port, &hint, &found) != 0 || !found) return 0;
    bool up = false;
    const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        u_long on = 1; ioctlsocket(s, FIONBIO, &on);                                 // senza aspettare: il tempo lo dà select
        connect(s, found->ai_addr, (int)found->ai_addrlen);
        fd_set done; FD_ZERO(&done); FD_SET(s, &done); timeval wait = { 0, 500000 };
        up = select(0, nullptr, &done, nullptr, &wait) > 0;                         // scrivibile = connesso; un rifiuto non lo rende scrivibile
        closesocket(s);
    }
    freeaddrinfo(found);
    return up ? 1 : 0;
}

// ---- accendere: il pacchetto magico, sei byte a FF e sedici volte il MAC, a tutta la rete sulla porta 9 ----
static bool SendWake()
{
    if (!NasCanWake() || !Sockets()) return false;
    char packet[102]; FillMemory(packet, 6, 0xFF);
    for (int i = 0; i < 16; i++) CopyMemory(packet + 6 + i * 6, g_cfg.mac, 6);
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (s == INVALID_SOCKET) return false;
    BOOL yes = TRUE; setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof(yes));
    sockaddr_in to = {}; to.sin_family = AF_INET; to.sin_port = htons(9);
    if (!g_cfg.broadcast[0] || InetPtonA(AF_INET, g_cfg.broadcast, &to.sin_addr) != 1) to.sin_addr.s_addr = INADDR_BROADCAST;
    // Con più schede di rete il pacchetto deve uscire da quella che arriva al NAS: una «connessione» UDP verso di lui (non manda
    // niente) fa scegliere la strada a Windows, e l'indirizzo locale che ne esce è quello a cui legare il socket
    sockaddr_in nas = {}; nas.sin_family = AF_INET; nas.sin_port = htons(9);
    if (InetPtonA(AF_INET, g_cfg.host, &nas.sin_addr) == 1) {
        const SOCKET route = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (route != INVALID_SOCKET) {
            sockaddr_in local = {}; int n = sizeof(local);
            if (connect(route, (const sockaddr*)&nas, sizeof(nas)) == 0 && getsockname(route, (sockaddr*)&local, &n) == 0) { local.sin_port = 0; bind(s, (const sockaddr*)&local, sizeof(local)); }
            closesocket(route);
        }
    }
    int sent = 0;
    for (int i = 0; i < 3; i++) if (sendto(s, packet, sizeof(packet), 0, (const sockaddr*)&to, sizeof(to)) == sizeof(packet)) sent++;
    closesocket(s);
    return sent > 0;
}

// ---- spegnere: ssh.exe di Windows, dal suo posto e non dal PATH, col comando delle impostazioni come un solo argomento ----
static bool SendStop()
{
    if (!NasCanStop()) return false;
    wchar_t exe[MAX_PATH]; const UINT n = GetSystemDirectoryW(exe, MAX_PATH - 20); if (!n || n > MAX_PATH - 20) return false;
    lstrcatW(exe, L"\\OpenSSH\\ssh.exe");
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) { LogLine("nas: the Windows OpenSSH client (ssh.exe) is not installed"); return false; }
    wchar_t ssh[64], off[160]; MultiByteToWideChar(CP_UTF8, 0, g_cfg.ssh, -1, ssh, 64); MultiByteToWideChar(CP_UTF8, 0, g_cfg.off, -1, off, 160);
    // BatchMode: mai una richiesta di password, né qui né in una finestra. «--»: quello che segue non è un'opzione
    Lb cmd; cmd.c(L'"').t(exe).t(L"\" -o BatchMode=yes -o ConnectTimeout=5 -- ").t(ssh).t(L" \"").t(off).c(L'"');
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exe, cmd.s, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}

static void Wait(int what) { g_pending = what; g_failed = 0; g_since = GetTickCount64(); InterlockedExchange(&g_fast, 1); }
bool NasTurnOn()
{
    if (g_pending || !SendWake()) return false;
    LogLine("nas: wake sent"); Wait(NAS_STARTING); return true;
}
bool NasTurnOff()
{
    if (g_pending || !SendStop()) return false;
    LogLine("nas: shutdown sent"); Wait(NAS_STOPPING); return true;
}

// ---- lo stato da mostrare (sul thread della finestra, a ogni secondo): quello che dice la porta, e quello che si sta aspettando ----
void NasTick(State& s)
{
    s.nas = NasConfigured(); if (!s.nas) return;
    lstrcpynW(s.nasName, g_cfg.name[0] ? g_cfg.name : L"NAS", 24);
    const ULONGLONG waited = GetTickCount64() - g_since;
    // un'attesa finisce quando la porta dice quello che si aspettava, o quando è passato troppo tempo
    if (g_pending == NAS_STARTING) { if (s.nasUp == 1) g_pending = 0; else if (waited > START_WAIT_MS) { g_pending = 0; g_failed = NAS_START_FAILED; LogLine("nas: no answer three minutes after the wake"); } }
    else if (g_pending == NAS_STOPPING) { if (s.nasUp == 0) g_pending = 0; else if (waited > STOP_WAIT_MS) { g_pending = 0; g_failed = NAS_STOP_FAILED; LogLine("nas: still answering a minute after the shutdown"); } }
    if (!g_pending) InterlockedExchange(&g_fast, 0);
    // un'attesa scaduta resta scritta finché la porta non cambia idea
    if ((g_failed == NAS_START_FAILED && s.nasUp == 1) || (g_failed == NAS_STOP_FAILED && s.nasUp == 0)) g_failed = 0;
    s.nasState = g_pending ? g_pending : g_failed ? g_failed : s.nasUp == 1 ? NAS_ONLINE : s.nasUp == 0 ? NAS_OFFLINE : NAS_UNKNOWN;
    // il tasto fa qualcosa se non si sta già aspettando, e se le impostazioni hanno quello che serve per l'azione di questo stato
    const bool on = s.nasState == NAS_ONLINE || s.nasState == NAS_STOP_FAILED, off = s.nasState == NAS_OFFLINE || s.nasState == NAS_START_FAILED;
    s.nasCan = (on && NasCanStop()) || (off && NasCanWake());
}
