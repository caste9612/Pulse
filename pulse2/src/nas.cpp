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
//   nas_path=<cartella>[;<cartella>]   le sue cartelle di cui leggere lo spazio (un'unità di rete come S:\ o \\nome\cartella),
//                                 fino a quattro, sommate; senza, la riga dice solo se è acceso
//
// Acceso o spento: una connessione alla porta, che deve riuscire entro mezzo secondo. La fa il thread delle letture lente ogni dieci
// secondi, ogni due mentre si aspetta che si accenda o si spenga. Accendere: il pacchetto magico, tre volte. Spegnere: ssh.exe di
// Windows col comando delle impostazioni, senza finestra e senza mai una password (BatchMode); lo spegnimento è riuscito quando il
// NAS smette di rispondere, qualunque cosa dica ssh, che di solito viene buttato fuori a metà. Fa eccezione il comando che là
// finisce con un errore (manca il permesso, il comando non esiste): ssh lo riferisce, e allora non si aspetta un minuto per dirlo.
#include <winsock2.h>
#include <ws2tcpip.h>
#include "app.h"
#include <winnetwk.h>

enum { NPATH = 4 };
struct NasConfig { wchar_t name[24], path[NPATH][100]; char host[64], broadcast[64], ssh[64], off[160]; unsigned char mac[6]; bool hasMac; int port, npath; };
static NasConfig g_cfg;
static volatile LONG g_fast;                                                          // si aspetta un cambio: il thread chiede più spesso
// quello che è stato chiesto e non è ancora successo (0 niente, NAS_STARTING, NAS_STOPPING), da quando, e com'è finita l'ultima
// attesa scaduta (0 niente, NAS_START_FAILED, NAS_STOP_FAILED). Solo il thread della finestra li tocca
static int g_pending, g_failed; static ULONGLONG g_since, g_wakeAt;                   // g_wakeAt: quando è partito l'ultimo pacchetto di accensione
enum { START_WAIT_MS = 180000, STOP_WAIT_MS = 60000, WAKE_AGAIN_MS = 10000 };
// ssh mentre gira: il processo e il capo da leggere del tubo dei suoi errori. Com'è finito l'ultimo: -1 gira ancora o non è mai
// partito, altrimenti il suo codice di uscita; g_why è l'ultima riga che ha scritto, il perché di un rifiuto
static HANDLE g_ssh, g_sshErr; static int g_sshCode = -1;
static char g_why[96], g_line[96]; static int g_lineLen;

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
    // le cartelle, separate da punto e virgola: ognuna finisce con una barra, come la vuole GetDiskFreeSpaceEx
    else if (!lstrcmpA(key, "path")) {
        wchar_t w[512]; g_cfg.npath = 0;
        if (!MultiByteToWideChar(CP_UTF8, 0, v, -1, w, 512)) return;
        for (const wchar_t* p = w; *p && g_cfg.npath < NPATH; ) {
            const wchar_t* e = p; while (*e && *e != L';') e++;
            while (p < e && *p == L' ') p++;
            const wchar_t* last = e; while (last > p && last[-1] == L' ') last--;
            const int n = (int)(last - p);
            if (n > 1 && n < 98) { wchar_t* d = g_cfg.path[g_cfg.npath++]; CopyMemory(d, p, n * sizeof(wchar_t)); d[n] = 0; if (d[n - 1] != L'\\') { d[n] = L'\\'; d[n + 1] = 0; } }
            p = *e ? e + 1 : e;
        }
    }
}
// Lo stesso giudizio di NasSet, senza prendere il valore: la finestra del NAS lo usa per dire quale campo non va, invece di
// scartarlo in silenzio. Un campo vuoto va sempre bene: quella riga non ci sarà
bool NasValid(const char* key, const char* v)
{
    const int len = lstrlenA(v); if (!len) return true;
    if (!lstrcmpA(key, "host")) return len < 64 && Plain(v, ".-");
    if (!lstrcmpA(key, "broadcast")) return len < 64 && Plain(v, ".");
    if (!lstrcmpA(key, "mac")) { unsigned char mac[6]; return ParseMac(v, mac); }
    if (!lstrcmpA(key, "port")) { int p = 0; const char* c = v; for (; *c >= '0' && *c <= '9' && p < 100000; c++) p = p * 10 + (*c - '0'); return !*c && p > 0 && p < 65536; }
    if (!lstrcmpA(key, "ssh")) return len < 64 && *v != '-' && Plain(v, "._@-");
    if (!lstrcmpA(key, "off")) { if (len >= 160 || v[len - 1] == '\\') return false; for (const char* c = v; *c; c++) if (*c == '"' || (unsigned char)*c < 32) return false; return true; }
    return len < 400;                                                                // il nome e le cartelle: testo qualsiasi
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

// ---- quanto posto c'è (sul thread delle letture lente, e solo subito dopo che la porta ha risposto: verso un NAS spento questa
// chiamata aspetterebbe a lungo). Le cartelle si sommano; se anche una sola non si legge non si dice niente, mai una somma a metà ----
// Lo spazio di una cartella. Un'unità di rete che Windows non ha ricollegato (il NAS era spento all'accesso) resta «non disponibile»
// finché qualcuno non la apre in Esplora file, anche col NAS di nuovo acceso: allora si chiede alla cartella a cui punta, col suo
// nome di rete, che non ha bisogno dell'unità
static bool SpaceOf(const wchar_t* path, ULARGE_INTEGER& free, ULARGE_INTEGER& total)
{
    ULARGE_INTEGER avail;
    if (GetDiskFreeSpaceExW(path, &avail, &total, &free) && total.QuadPart) return true;
    if (!path[0] || path[1] != L':') return false;
    wchar_t drive[3] = { path[0], L':', 0 }, remote[MAX_PATH]; DWORD n = MAX_PATH - 2; remote[0] = 0;
    const DWORD r = WNetGetConnectionW(drive, remote, &n);                          // per un'unità ricordata e non collegata risponde 1201, col nome
    if ((r != NO_ERROR && r != ERROR_CONNECTION_UNAVAIL) || remote[0] != L'\\') return false;
    lstrcatW(remote, L"\\");
    return GetDiskFreeSpaceExW(remote, &avail, &total, &free) && total.QuadPart;
}
bool NasSpace(float& freeGb, float& totalGb)
{
    freeGb = totalGb = 0; if (!g_cfg.npath) return false;
    double fr = 0, tot = 0;
    for (int i = 0; i < g_cfg.npath; i++) {
        ULARGE_INTEGER total, free;
        if (!SpaceOf(g_cfg.path[i], free, total)) return false;
        fr += (double)free.QuadPart; tot += (double)total.QuadPart;
    }
    freeGb = (float)(fr / 1073741824.0); totalGb = (float)(tot / 1073741824.0);
    return true;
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
static void SshForget()                                                              // un comando nuovo: di quello di prima non resta niente
{
    if (g_ssh) { CloseHandle(g_ssh); g_ssh = nullptr; }
    if (g_sshErr) { CloseHandle(g_sshErr); g_sshErr = nullptr; }
    g_sshCode = -1; g_why[0] = 0; g_lineLen = 0;
}
static bool SendStop()
{
    if (!NasCanStop()) return false;
    wchar_t exe[MAX_PATH]; const UINT n = GetSystemDirectoryW(exe, MAX_PATH - 20); if (!n || n > MAX_PATH - 20) return false;
    lstrcatW(exe, L"\\OpenSSH\\ssh.exe");
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) { LogLine("nas: the Windows OpenSSH client (ssh.exe) is not installed"); return false; }
    wchar_t ssh[64], off[160]; MultiByteToWideChar(CP_UTF8, 0, g_cfg.ssh, -1, ssh, 64); MultiByteToWideChar(CP_UTF8, 0, g_cfg.off, -1, off, 160);
    // BatchMode: mai una richiesta di password, né qui né in una finestra. «--»: quello che segue non è un'opzione
    Lb cmd; cmd.c(L'"').t(exe).t(L"\" -o BatchMode=yes -o ConnectTimeout=5 -- ").t(ssh).t(L" \"").t(off).c(L'"');
    // Quello che ssh scrive tra gli errori arriva qui per un tubo: è lì che il NAS dice perché non si spegne. Entrata e uscita
    // vanno a NUL. Il processo eredita questi due handle e nessun altro di Pulse (la lista li nomina uno per uno)
    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE }; HANDLE rd = nullptr, wr = nullptr;
    const HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    static ULONG_PTR attr[32]; SIZE_T need = 0; InitializeProcThreadAttributeList(nullptr, 1, 0, &need);
    LPPROC_THREAD_ATTRIBUTE_LIST list = (LPPROC_THREAD_ATTRIBUTE_LIST)attr; HANDLE both[2]; bool ok = false; PROCESS_INFORMATION pi = {};
    if (nul != INVALID_HANDLE_VALUE && CreatePipe(&rd, &wr, &sa, 0) && need && need <= sizeof(attr) && InitializeProcThreadAttributeList(list, 1, 0, &need)) {
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0); both[0] = nul; both[1] = wr;
        STARTUPINFOEXW si = {}; si.StartupInfo.cb = sizeof(si); si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = si.StartupInfo.hStdOutput = nul; si.StartupInfo.hStdError = wr; si.lpAttributeList = list;
        ok = UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, both, sizeof(both), nullptr, nullptr)
            && CreateProcessW(exe, cmd.s, nullptr, nullptr, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi);
        DeleteProcThreadAttributeList(list);
    }
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (wr) CloseHandle(wr);                                                        // l'altro capo ora è solo di ssh: quando esce, il tubo finisce
    if (!ok) { if (rd) CloseHandle(rd); return false; }
    CloseHandle(pi.hThread);
    SshForget(); g_ssh = pi.hProcess; g_sshErr = rd;
    return true;
}
// A ogni secondo, finché ssh gira: si legge quello che ha scritto (senza mai aspettare) e, quando è uscito, come è finito. Di
// quello che scrive resta l'ultima riga, solo caratteri che si stampano: prima possono esserci suoi avvisi
static void SshPoll()
{
    if (!g_ssh) return;
    const bool done = WaitForSingleObject(g_ssh, 0) == WAIT_OBJECT_0;               // prima l'uscita, poi il tubo: così non resta niente da leggere
    for (DWORD avail = 0; PeekNamedPipe(g_sshErr, nullptr, 0, nullptr, &avail, nullptr) && avail; ) {
        char buf[256]; DWORD got = 0;
        if (!ReadFile(g_sshErr, buf, avail < sizeof(buf) ? avail : (DWORD)sizeof(buf), &got, nullptr) || !got) break;
        for (DWORD i = 0; i < got; i++) {
            const char c = buf[i];
            if (c == '\n' || c == '\r') { if (g_lineLen) { g_line[g_lineLen] = 0; lstrcpyA(g_why, g_line); g_lineLen = 0; } }
            else if (c >= 32 && c < 127 && g_lineLen < (int)sizeof(g_line) - 1) g_line[g_lineLen++] = c;
        }
    }
    if (!done) return;
    if (g_lineLen) { g_line[g_lineLen] = 0; lstrcpyA(g_why, g_line); g_lineLen = 0; }
    DWORD code = 0; GetExitCodeProcess(g_ssh, &code); g_sshCode = (int)code;
    CloseHandle(g_ssh); CloseHandle(g_sshErr); g_ssh = g_sshErr = nullptr;
    if (code) { char line[160]; wsprintfA(line, "nas: ssh returned %d%s%s", g_sshCode, g_why[0] ? ": " : "", g_why); LogLine(line); }
}

static void Wait(int what) { g_pending = what; g_failed = 0; g_since = GetTickCount64(); InterlockedExchange(&g_fast, 1); }
bool NasTurnOn()
{
    if (g_pending || !SendWake()) return false;
    LogLine("nas: wake sent"); Wait(NAS_STARTING); g_wakeAt = GetTickCount64(); return true;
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
    SshPoll();
    const ULONGLONG waited = GetTickCount64() - g_since;
    // un'attesa finisce quando la porta dice quello che si aspettava, o quando è passato troppo tempo
    if (g_pending == NAS_STARTING) {
        if (s.nasUp == 1) g_pending = 0;
        else if (waited > START_WAIT_MS) { g_pending = 0; g_failed = NAS_START_FAILED; LogLine("nas: no answer three minutes after the wake"); }
        // Il pacchetto si ripete ogni dieci secondi finché si aspetta: uno solo va perso se il NAS si sta ancora spegnendo (la sua
        // porta tace molto prima che sia spento davvero, e fino ad allora non lo ascolta) o se la rete lo lascia cadere
        else if (GetTickCount64() - g_wakeAt >= WAKE_AGAIN_MS) { SendWake(); g_wakeAt = GetTickCount64(); }
    }
    else if (g_pending == NAS_STOPPING) {
        if (s.nasUp == 0) g_pending = 0;
        // Il comando è finito là con un errore suo (da 1 a 254; 255 è di ssh, anche quando il NAS lo butta fuori spegnendosi): non
        // si spegnerà, inutile aspettare. Se invece si stava spegnendo lo stesso, la riga si corregge quando smette di rispondere
        else if (g_sshCode > 0 && g_sshCode < 255) { g_pending = 0; g_failed = NAS_STOP_FAILED; }
        else if (waited > STOP_WAIT_MS) { g_pending = 0; g_failed = NAS_STOP_FAILED; LogLine("nas: still answering a minute after the shutdown"); }
    }
    if (!g_pending) InterlockedExchange(&g_fast, 0);
    // un'attesa scaduta resta scritta finché la porta non cambia idea
    if ((g_failed == NAS_START_FAILED && s.nasUp == 1) || (g_failed == NAS_STOP_FAILED && s.nasUp == 0)) g_failed = 0;
    s.nasState = g_pending ? g_pending : g_failed ? g_failed : s.nasUp == 1 ? NAS_ONLINE : s.nasUp == 0 ? NAS_OFFLINE : NAS_UNKNOWN;
    // mentre si aspetta: da quanto (il riquadro lo scrive accanto allo stato)
    s.nasWaitSec = g_pending ? (int)((GetTickCount64() - g_since) / 1000) : 0;
    if (s.nasUp != 1) s.nasFreeGb = s.nasTotalGb = 0;                                // lo spazio vale solo mentre risponde
    // il perché, se ssh ne ha dato uno: vale finché la riga dice che non si è spento
    s.nasWhy[0] = 0; if (s.nasState == NAS_STOP_FAILED && g_sshCode > 0 && g_why[0]) MultiByteToWideChar(CP_ACP, 0, g_why, -1, s.nasWhy, 96);
    // il tasto fa qualcosa se non si sta già aspettando, e se le impostazioni hanno quello che serve per l'azione di questo stato
    const bool on = s.nasState == NAS_ONLINE || s.nasState == NAS_STOP_FAILED, off = s.nasState == NAS_OFFLINE || s.nasState == NAS_START_FAILED;
    s.nasCan = (on && NasCanStop()) || (off && NasCanWake());
}
