// Le letture veloci, una volta al secondo sul thread della finestra: CPU e ogni core, memoria, disco, rete. Chiamate dirette a
// Windows, le stesse di Pulse 1.x (NativeMetrics.cs); nessuna vuole i diritti di amministratore. Una lettura che fallisce lascia il
// valore di prima: il pannello non mostra mai un numero inventato.
#include <winsock2.h>
#include <ws2ipdef.h>
#include "app.h"
#include <winternl.h>
#include <iphlpapi.h>

// ---- la scala dei grafici ----
// Un grafico ha sempre 60 punti. Sulla scala di un minuto un punto è un secondo; sulle altre è il valore più alto di 5, 15 o 60
// secondi, così un picco resta alto quanto è stato. Qui stanno i secondi dell'ultima ora, per le nove serie; i punti si rifanno da
// loro a ogni secondo, e cambiando scala si ha subito tutto il passato che c'è. I punti hanno confini fissi (multipli del loro
// numero di secondi), così il grafico scorre di un passo quando un punto è completo e l'ultimo, incompleto, cresce sul posto.
enum { RING = 3600, NSERIES = 9, S_CT = 3, S_GT = 4 };                               // le serie 3 e 4 sono le temperature: NONE dove non c'erano
static float g_ring[NSERIES][RING]; static unsigned g_seconds; static int g_scale;
static const int kStepSec[4] = { 1, 5, 15, 60 };
int GraphScale() { return g_scale; }
int GraphStepSeconds() { return kStepSec[g_scale]; }
static void Rebuild(State& s)
{
    float* h[NSERIES] = { s.hCpu, s.hRam, s.hGpu, s.hCt, s.hGt, s.hDown, s.hUp, s.hDr, s.hDw };
    const unsigned n = (unsigned)kStepSec[g_scale], T = g_seconds; if (!T) return;
    const unsigned newest = (T - 1) / n, oldest = T > RING ? T - RING : 0;           // l'ultimo punto, e il secondo più vecchio che c'è ancora
    for (int j = 0; j < HIST; j++) {
        const unsigned back = (unsigned)(HIST - 1 - j);
        for (int k = 0; k < NSERIES; k++) {
            float v = k == S_CT || k == S_GT ? NONE : 0;                             // prima dell'avvio: niente
            if (newest >= back) {
                unsigned from = (newest - back) * n, to = from + n; if (to > T) to = T; if (from < oldest) from = oldest;
                for (unsigned t = from; t < to; t++) { const float x = g_ring[k][t % RING]; if (x > v) v = x; }
            }
            h[k][j] = v;
        }
    }
}
void MetricsSetScale(State& s, int scale) { g_scale = scale < 0 || scale > 3 ? 0 : scale; Rebuild(s); }

Nice NiceScale(float m)
{
    static const wchar_t* unit[3] = { L" KB/s", L" MB/s", L" GB/s" };
    static const int step[9] = { 1, 2, 5, 10, 20, 50, 100, 200, 500 };
    const float lowest = 100 * 1024.f, highest = 10 * 1073741824.f;
    Nice best = { highest, L"10 GB/s" };
    float base = 1024;
    for (int u = 0; u < 3; u++, base *= 1024)
        for (int k = 0; k < 9; k++) {
            float max = step[k] * base;
            if (max < lowest || max > highest || max < m) continue;
            Nice n; n.max = max; Sb b; b.i(step[k]).t(unit[u]); lstrcpynW(n.label, b.s, 16);
            return n;
        }
    return best;
}

// ---- CPU: i tempi di ogni processore logico (NtQuerySystemInformation, classe 8) ----
struct ProcPerf { LARGE_INTEGER idle, kernel, user, dpc, interrupt; ULONG interruptCount; };   // 48 byte; kernel comprende idle
static ProcPerf g_prevCpu[MAXCORE];
static int g_prevCores;

static void ReadCpu(State& s)
{
    static ProcPerf cur[MAXCORE];
    ULONG len = 0;
    if (NtQuerySystemInformation((SYSTEM_INFORMATION_CLASS)8, cur, sizeof(cur), &len) < 0) return;
    int n = (int)(len / sizeof(ProcPerf));
    if (n <= 0 || n > MAXCORE) return;
    if (n == g_prevCores) {
        float sum = 0;
        for (int i = 0; i < n; i++) {
            LONGLONG idle = cur[i].idle.QuadPart - g_prevCpu[i].idle.QuadPart;
            LONGLONG total = (cur[i].kernel.QuadPart + cur[i].user.QuadPart) - (g_prevCpu[i].kernel.QuadPart + g_prevCpu[i].user.QuadPart);
            float load = total > 0 ? Clampf(1 - (float)idle / (float)total, 0, 1) : 0;
            s.cores[i] = load; sum += load;
        }
        s.ncore = n; s.coresInUse = sum; s.cpu = sum / n * 100;
    }
    CopyMemory(g_prevCpu, cur, n * sizeof(ProcPerf)); g_prevCores = n;
}

// quali processori logici stanno sullo stesso core fisico: una volta, all'avvio
static void ReadTopology(State& s)
{
    for (int i = 0; i < MAXCORE; i++) s.phys[i] = (unsigned char)(i & 255);
    DWORD len = 0; GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    if (!len) return;
    BYTE* buf = (BYTE*)HeapAlloc(GetProcessHeap(), 0, len);
    if (!buf) return;
    if (GetLogicalProcessorInformationEx(RelationProcessorCore, (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)buf, &len)) {
        int core = 0;
        for (DWORD off = 0; off < len; core++) {
            auto* e = (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)(buf + off);
            if (e->Relationship == RelationProcessorCore && e->Processor.GroupCount > 0 && e->Processor.GroupMask[0].Group == 0)
                for (int b = 0; b < 64; b++) if (e->Processor.GroupMask[0].Mask & ((KAFFINITY)1 << b)) s.phys[b] = (unsigned char)(core & 255);
            if (!e->Size) break;
            off += e->Size;
        }
    }
    HeapFree(GetProcessHeap(), 0, buf);
}

// ---- memoria: totale e disponibile, e le liste delle pagine per la barra (in uso, modificata, in cache, libera) ----
struct MemList { SIZE_T zero, free, modified, modifiedNoWrite, bad, byPriority[8], repurposed[8], modifiedPageFile; };
struct PageFile { ULONG next, total, inUse, peak; UNICODE_STRING name; };               // in pagine (classe 18)

static void ReadRam(State& s)
{
    const float GB = 1073741824.f;
    MEMORYSTATUSEX m = { sizeof(m) };
    if (!GlobalMemoryStatusEx(&m) || !m.ullTotalPhys) return;
    s.ramTotal = m.ullTotalPhys / GB; s.ramAvail = m.ullAvailPhys / GB; s.ramUsed = s.ramTotal - s.ramAvail; s.ramPct = s.ramUsed / s.ramTotal * 100;
    MemList ml; ULONG len = 0;
    if (NtQuerySystemInformation((SYSTEM_INFORMATION_CLASS)80, &ml, sizeof(ml), &len) >= 0) {
        SYSTEM_INFO si; GetSystemInfo(&si);
        float page = si.dwPageSize / GB; SIZE_T standby = 0;
        for (int i = 0; i < 8; i++) standby += ml.byPriority[i];
        s.ramFree = (ml.zero + ml.free) * page; s.ramModified = ml.modified * page; s.ramStandby = standby * page;
        s.ramInUse = s.ramTotal - s.ramFree - s.ramModified - s.ramStandby; if (s.ramInUse < 0) s.ramInUse = 0;
        s.ramParts = true;
    } else s.ramParts = false;                                                       // senza le liste: la barra mostra usata e disponibile
    // per il tooltip: quanta memoria i programmi hanno chiesto contro il limite (RAM più file di paging), e il file di paging vero
    s.commitLimit = m.ullTotalPageFile / GB; s.commit = (m.ullTotalPageFile - m.ullAvailPageFile) / GB;
    static BYTE pf[4096]; s.pageTotal = s.pageUsed = 0;
    if (NtQuerySystemInformation((SYSTEM_INFORMATION_CLASS)18, pf, sizeof(pf), &len) >= 0 && len >= sizeof(PageFile)) {
        SYSTEM_INFO si; GetSystemInfo(&si); float page = si.dwPageSize / GB;
        for (ULONG off = 0; off + sizeof(PageFile) <= len;) {
            const PageFile* e = (const PageFile*)(pf + off);
            s.pageTotal += e->total * page; s.pageUsed += e->inUse * page;
            if (!e->next) break;
            off += e->next;
        }
    }
}

// ---- disco: i byte letti e scritti da tutto il sistema (NtQuerySystemInformation, classe 2) ----
static LONGLONG g_prevRead, g_prevWrite; static bool g_haveIo;

static void ReadDisk(State& s, float seconds)
{
    static BYTE buf[1024]; ULONG len = 0;
    LONG st = NtQuerySystemInformation((SYSTEM_INFORMATION_CLASS)2, buf, sizeof(buf), &len);
    if (st < 0 && len && len <= sizeof(buf)) st = NtQuerySystemInformation((SYSTEM_INFORMATION_CLASS)2, buf, len, &len);
    if (st < 0) return;
    const LARGE_INTEGER* v = (const LARGE_INTEGER*)buf;                              // tempo di idle, poi byte letti, scritti, altri
    LONGLONG rd = v[1].QuadPart, wr = v[2].QuadPart;
    if (g_haveIo && seconds > 0) {
        s.dr = rd >= g_prevRead ? (float)(rd - g_prevRead) / seconds : 0;
        s.dw = wr >= g_prevWrite ? (float)(wr - g_prevWrite) / seconds : 0;
    }
    g_prevRead = rd; g_prevWrite = wr; g_haveIo = true;
}

// ---- rete: solo le schede fisiche accese (i filtri WFP e QoS conterebbero lo stesso traffico più volte). Le schede si scelgono
// ogni dieci secondi dalla tabella intera, e ogni secondo si leggono solo quelle ----
enum { MAXNIC = 16 };
static NET_LUID g_nic[MAXNIC]; static ULONG64 g_nicIn[MAXNIC], g_nicOut[MAXNIC]; static int g_nnic; static int g_nicAge = 1000;

static void ChooseNics()
{
    MIB_IF_TABLE2* t = nullptr;
    if (GetIfTable2(&t) != NO_ERROR || !t) return;
    NET_LUID nic[MAXNIC]; ULONG64 in[MAXNIC], out[MAXNIC]; int n = 0;
    for (ULONG i = 0; i < t->NumEntries && n < MAXNIC; i++) {
        const MIB_IF_ROW2& r = t->Table[i];
        if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.OperStatus != IfOperStatusUp || r.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        nic[n] = r.InterfaceLuid; in[n] = r.InOctets; out[n] = r.OutOctets;
        // una scheda già seguita tiene i suoi contatori di prima, così il secondo in corso non si perde
        for (int k = 0; k < g_nnic; k++) if (g_nic[k].Value == r.InterfaceLuid.Value) { in[n] = g_nicIn[k]; out[n] = g_nicOut[k]; }
        n++;
    }
    FreeMibTable(t);
    CopyMemory(g_nic, nic, sizeof(nic)); CopyMemory(g_nicIn, in, sizeof(in)); CopyMemory(g_nicOut, out, sizeof(out)); g_nnic = n; g_nicAge = 0;
}

static void ReadNet(State& s, float seconds)
{
    if (++g_nicAge >= 10) { bool first = g_nicAge >= 1000; ChooseNics(); if (first) return; }
    ULONG64 din = 0, dout = 0; bool lost = false;
    for (int i = 0; i < g_nnic; i++) {
        MIB_IF_ROW2 r; ZeroMemory(&r, sizeof(r)); r.InterfaceLuid = g_nic[i];
        if (GetIfEntry2(&r) != NO_ERROR || r.OperStatus != IfOperStatusUp) { lost = true; continue; }
        if (r.InOctets >= g_nicIn[i]) din += r.InOctets - g_nicIn[i];
        if (r.OutOctets >= g_nicOut[i]) dout += r.OutOctets - g_nicOut[i];
        g_nicIn[i] = r.InOctets; g_nicOut[i] = r.OutOctets;
    }
    if (seconds > 0) { s.down = (float)din / seconds; s.up = (float)dout / seconds; }
    if (lost) g_nicAge = 1000;                                                       // una scheda è sparita: si risceglie al prossimo secondo
}

// ---- quanto prende il PC dalla presa ----
// Una stima fatta di due letture e di tre correzioni, con numeri presi da misure pubblicate e controllati sul PC di riferimento:
//   - la CPU: la potenza che dichiara lei (dal processo dei sensori), più un 10 % che la scheda madre perde per alimentarla e che
//     lei non vede. Senza quella lettura si stima dal carico, con una curva che sale subito e poi piano, come fanno i processori
//     (il primo core al lavoro costa molto più dell'ultimo), tra un minimo e un massimo che crescono coi core; più bassi se c'è
//     una batteria, cioè su un portatile;
//   - la scheda video: quella che dichiara lei, tutta la scheda. Senza lettura non si aggiunge niente;
//   - il resto (scheda madre, memoria, dischi, ventole): 30 W a riposo, fino a 50 sotto carico;
//   - l'alimentatore: rende l'85 % sotto i 100 W e arriva al 91 % da 250 W in su (un 80 Plus Gold); il resto è calore.
Power EstimatePower(const State& s)
{
    static int battery = -1;
    if (battery < 0) { SYSTEM_POWER_STATUS ps; battery = GetSystemPowerStatus(&ps) && !(ps.BatteryFlag & 128) && ps.BatteryFlag != 255 ? 1 : 0; }
    Power p = {};
    p.cpuRead = Has(s.cpuWatt) && s.cpuWatt > 0; p.gpuRead = s.gpuOk && Has(s.gpuWatt) && s.gpuWatt > 0;
    const float load = Clampf(s.cpu / 100, 0, 1);
    if (p.cpuRead) p.cpu = s.cpuWatt * 1.10f;
    else {
        int cores = 0; for (int i = 0; i < s.ncore; i++) if (i == 0 || s.phys[i] != s.phys[i - 1]) cores++;
        if (cores < 1) cores = 4;
        const float lo = battery ? Clampf(.5f * cores, 2, 6) : Clampf(1.25f * cores, 8, 25), hi = battery ? Clampf(5.5f * cores, 15, 80) : Clampf(14.f * cores, 45, 250);
        p.cpu = (lo + (hi - lo) * sqrtf(load)) * 1.10f;
    }
    p.gpu = p.gpuRead ? s.gpuWatt : 0;
    const float busy = s.gpuOk && s.gpu / 100 > load ? Clampf(s.gpu / 100, 0, 1) : load;
    p.rest = (battery ? 8 : 30) + (battery ? 7 : 20) * busy;
    const float dc = p.cpu + p.gpu + p.rest, eff = .85f + .06f * Clampf((dc - 85) / 170, 0, 1);
    p.wall = dc / eff; p.loss = p.wall - dc;
    return p;
}

// ---- il secondo ----
static LARGE_INTEGER g_freq, g_last;

void MetricsInit(State& s)
{
    ZeroMemory(&s, sizeof(s));
    s.cpuTemp = s.cpuWatt = s.gpuTemp = s.gpuWatt = s.pingMs = NONE;
    for (int i = 0; i < HIST; i++) s.hCt[i] = s.hGt[i] = NONE;
    g_seconds = 0;
    ReadTopology(s);
    QueryPerformanceFrequency(&g_freq); QueryPerformanceCounter(&g_last);
    ReadCpu(s); ReadRam(s); ReadDisk(s, 0); ReadNet(s, 0);                           // la prima lettura dà solo il punto di partenza
    s.uptimeSec = GetTickCount64() / 1000;
}

void MetricsTick(State& s)
{
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    float seconds = (float)((double)(now.QuadPart - g_last.QuadPart) / (double)g_freq.QuadPart); g_last = now;
    if (seconds < .05f) return;
    ReadCpu(s); ReadRam(s); ReadDisk(s, seconds); ReadNet(s, seconds);
    s.uptimeSec = GetTickCount64() / 1000;
    // il secondo appena letto va tra quelli dell'ultima ora, e i punti dei grafici si rifanno sulla scala in uso
    const float now9[NSERIES] = { s.cpu, s.ramPct, s.gpuOk ? s.gpu : 0, s.cpuTemp, s.gpuOk ? s.gpuTemp : NONE, s.down, s.up, s.dr, s.dw };
    for (int k = 0; k < NSERIES; k++) g_ring[k][g_seconds % RING] = now9[k];
    g_seconds++; Rebuild(s);
}
