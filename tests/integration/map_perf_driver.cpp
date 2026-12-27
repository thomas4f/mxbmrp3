// ============================================================================
// tests/integration/map_perf_driver.cpp
// Targeted CPU perf probe for the MAP HUD's per-frame rebuild.
//
// The general perf_driver.cpp calls Draw() in a tight loop with NO intervening
// callbacks, so any HUD that gates its rebuild on isDataDirty() is only rebuilt
// on the FIRST Draw and then serves cached primitives. That hides the map's real
// cost, because the map re-dirties itself on every rider-position update.
//
// This driver instead drives the REALISTIC hot loop: each "frame" it mutates the
// 50-rider positions, fires RaceTrackPosition (which marks the map dirty), then
// calls Draw (which rebuilds it). It sweeps map scenarios via the MXBMRP3_Test_Map*
// hooks and reports Draw cost for each, so the map's per-frame rebuild — and the
// effect of its ribbon-quad cache — is isolated as a delta over a map-off baseline.
//
//   x86_64-w64-mingw32-g++ -std=c++17 -O2 map_perf_driver.cpp -o map_perf_driver.exe
//   wine map_perf_driver.exe mxbmrp3_test.dlo
// ============================================================================
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <math.h>

// --- plugin API structs (match perf_driver.cpp / vendor/piboso/mxb_api.h) ---
struct SPluginsBikeEvent_t {
    char m_szRiderName[100]; char m_szBikeID[100]; char m_szBikeName[100];
    int a,b,c,d; float e; float f[2]; float g; float h[2]; float i;
    char m_szCategory[100]; char m_szTrackID[100]; char m_szTrackName[100];
    float m_fTrackLength; int m_iType; char m_szServerName[64]; int m_iServerType; char m_szGUID[100];
};
struct SPluginsRaceEvent_t { int m_iType; char m_szName[100]; char m_szTrackName[100]; float m_fTrackLength; };
struct SPluginsRaceSession_t { int m_iSession, m_iSessionState, m_iSessionLength, m_iSessionNumLaps, m_iConditions; float m_fAir; };
struct SPluginsRaceAddEntry_t {
    int m_iRaceNum; char m_szName[100], m_szBikeName[100], m_szBikeShortName[100], m_szCategory[100];
    int m_iUnactive, m_iNumberOfGears, m_iMaxRPM;
};
struct SPluginsRaceClassification_t { int m_iSession, m_iSessionState, m_iSessionTime, m_iNumEntries; };
struct SPluginsRaceClassificationEntry_t {
    int m_iRaceNum, m_iState, m_iBestLap, m_iBestLapNum, m_iNumLaps, m_iGap, m_iGapLaps, m_iPenalty, m_iPit;
};
struct SPluginsRaceTrackPosition_t { int m_iRaceNum; float m_fPosX, m_fPosY, m_fPosZ, m_fYaw, m_fTrackPos; int m_iCrashed; };
struct SPluginsTrackSegment_t { int m_iType; float m_fLength, m_fRadius, m_fAngle; float m_afStart[2]; float m_fHeight; };

#include "perf_scenario.h"   // buildPerfTrack() + PERF_RIDERS (needs the structs above)

typedef int  (*PFN_Startup)(char*);
typedef void (*PFN_Shutdown)();
typedef void (*PFN_DS)(void*, int);
typedef void (*PFN_Class)(void*, int, void*, int);
typedef void (*PFN_TrackPos)(int, void*, int);
typedef void (*PFN_Draw)(int, int*, void**, int*, void**);
typedef void (*PFN_TrackCenter)(int, void*, void*);
typedef void (*PFN_MapI)(int);
typedef long long (*PFN_MapProfile)(double*, double*, double*, double*, long long*, long long*);
typedef int  (*PFN_MapQuadStats)(double*, double*, int*);
static PFN_MapProfile MapProfile = nullptr;

static LARGE_INTEGER g_freq;
static uint64_t nowUs() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (uint64_t)(t.QuadPart * 1000000.0 / g_freq.QuadPart); }

static const int RIDERS = PERF_RIDERS;   // full 50-rider grid (API max)
static const double BUDGET_US = 2083.0;  // 480 fps frame budget

// Worst (highest) Draw p99 seen across every map-ON scenario. The gate in
// run_perf.sh checks this against the 480fps budget, so the heaviest realistic
// map path (full grid rebuilding on the long/complex circuit) is enforced too.
static double g_worstMapP99 = 0.0;

struct Stat {
    double* us; int n, cap;
    void init(int c) { cap = c; n = 0; us = (double*)malloc(sizeof(double)*c); }
    void add(double t) { if (n < cap) us[n++] = t; }
};
static int cmp(const void* a, const void* b) { double x=*(const double*)a,y=*(const double*)b; return x<y?-1:x>y?1:0; }
static double pct(Stat& s, double p) { if (!s.n) return 0; int i=(int)(p*(s.n-1)); return s.us[i]; }
static double avg(Stat& s) { double t=0; for (int i=0;i<s.n;++i) t+=s.us[i]; return s.n?t/s.n:0; }

static PFN_Draw Draw;
static PFN_TrackPos RaceTrackPosition;
static SPluginsRaceTrackPosition_t* g_pos;
static int g_lastNq = 0, g_lastNs = 0;  // primitives emitted to the engine last frame

// Run the realistic frame loop: mutate positions -> RaceTrackPosition (dirties
// the map) -> Draw (rebuilds). Time only the Draw. Returns sorted stats.
// Park every rider far outside the track so the ribbon culls away entirely and
// MapHud's off-track pointer fires on EVERY frame (renderOffTrackPointer). That
// path walks the world ribbon to find the nearest centerline sample, so it is the
// feature's worst case by construction.
//
// Every rider rather than just the player, because the driver does not resolve
// which race number the map considers local; moving all of them makes the
// question moot.
//
// WHAT THIS MEASURED (2026-08-25, 3 runs per config, medians of the `riders`
// phase; the whole-Draw column is useless for an effect this size under Wine --
// the map-OFF baseline shows a 165ms max against a 90us median):
//
//                    pointer out   pointer in    delta   % of 2.08ms budget
//   default (zoom off)      4.0          3.9     -0.10       -0.005%   <- control
//   zoom                    3.8          5.7     +1.90       +0.091%
//   zoom, off-track         3.9          5.9     +2.00       +0.096%
//
// So the worst case is ~2.1us, a tenth of a percent of the frame -- but ~17% of
// the map's own ~12.5us zoom rebuild, which is the number to quote when deciding
// whether more work belongs on this path.
//
// TWO THINGS THE TABLE DOES NOT SAY ON ITS OWN.
//
// `default` is the CONTROL, not a scenario: renderOffTrackPointer returns on its
// first line when zoom is off, so it cannot cost anything there. Its -0.1us is
// this harness's run-to-run drift, and it is what makes the +1.9 believable -- a
// single pair of runs put `default` at +0.5us, which would have been quoted as
// signal.
//
// And `zoom` is NOT a typical-riding number: the sweep scatters riders over
// 1600m while the zoom window is 100m, so the ribbon culls on most frames there
// too and the pointer fires. The proof is in the table -- `zoom` (5.7) and
// `zoom, off-track` (5.9) would not sit that close otherwise. BOTH zoom rows are
// worst-case; normal on-track riding pays the O(1) trackQuads test and nothing
// else, which is what the control row shows.
static bool g_offTrack = false;

static void runScenario(Stat& out, int frames) {
    out.init(frames);
    for (int i = 0; i < frames; ++i) {
        for (int r = 0; r < RIDERS; ++r) {
            g_pos[r].m_fTrackPos = (float)((i + r) % 1000) / 1000.0f;
            g_pos[r].m_fPosX = (float)((i * 3 + r * 7) % 1600);
            g_pos[r].m_fPosZ = (float)((i * 5 + r * 11) % 1600);
            g_pos[r].m_fYaw = (float)((i + r * 7) % 360);
            if (g_offTrack) {
                // Still MOVING (so the map re-dirties like any other frame), just
                // 40 km away from anything.
                g_pos[r].m_fPosX += 40000.0f;
                g_pos[r].m_fPosZ += 40000.0f;
            }
        }
        RaceTrackPosition(RIDERS, g_pos, (int)sizeof(g_pos[0]));
        int nq = 0, ns = 0; void *q, *s;
        uint64_t t0 = nowUs();
        Draw(0, &nq, &q, &ns, &s);
        out.add((double)(nowUs() - t0));
        g_lastNq = nq; g_lastNs = ns;
    }
    qsort(out.us, out.n, sizeof(double), cmp);
}

// --- Map > Trace: riders riding laps of the centreline -----------------------
// runScenario's positions jump metres a frame across the whole map, which the
// Trace keeps as straight strokes of two points: no measure of a real line.
// Here every rider rides the centreline (built from the same segments as the
// map, about 0.25 m a frame at 60 fps x 15 m/s, faster while filling), each lap
// on a slightly different line, so the trace holds what a long session holds.
static float* g_lineX = nullptr;
static float* g_lineZ = nullptr;
static int g_lineN = 0;                 // one sample per metre
static double g_ridden[PERF_RIDERS];    // metres each rider has ridden

static void buildRideLine(const SPluginsTrackSegment_t* segs, int n, float total) {
    g_lineN = (int)total;
    g_lineX = (float*)calloc((size_t)g_lineN + 1, sizeof(float));
    g_lineZ = (float*)calloc((size_t)g_lineN + 1, sizeof(float));
    double x = segs[0].m_afStart[0], z = segs[0].m_afStart[1];
    double heading = segs[0].m_fAngle * 3.14159265358979 / 180.0;
    double along = 0.0;
    int out = 0;
    for (int i = 0; i < n && out <= g_lineN; ++i) {
        const double len = segs[i].m_fLength;
        const double turn = (segs[i].m_iType != 0 && segs[i].m_fRadius != 0.0f) ? 1.0 / segs[i].m_fRadius : 0.0;
        for (double d = 0.0; d < len; d += 0.25) {
            const double step = (len - d < 0.25) ? len - d : 0.25;
            heading += turn * step;
            x += sin(heading) * step;
            z += cos(heading) * step;
            along += step;
            while (out <= g_lineN && out <= along) { g_lineX[out] = (float)x; g_lineZ[out] = (float)z; ++out; }
        }
    }
    for (; out <= g_lineN; ++out) { g_lineX[out] = (float)x; g_lineZ[out] = (float)z; }
}

static void rideFrame(float metres) {
    for (int r = 0; r < RIDERS; ++r) {
        g_ridden[r] += metres * (1.0 + 0.004 * r);
        const double s = g_ridden[r] + 37.0 * r;
        const int lap = (int)(s / g_lineN);
        const int i = (int)s % g_lineN;
        const int j = (i + 1) % g_lineN;
        const float dx = g_lineX[j] - g_lineX[i], dz = g_lineZ[j] - g_lineZ[i];
        const float len = sqrtf(dx * dx + dz * dz) + 1e-6f;
        // A different line each lap, up to 3 m either side, wandering within it.
        const float lateral = 3.0f * sinf(0.9f * lap + 0.37f * r + (float)i * 0.013f);
        g_pos[r].m_fPosX = g_lineX[i] - dz / len * lateral;
        g_pos[r].m_fPosZ = g_lineZ[i] + dx / len * lateral;
        g_pos[r].m_fTrackPos = (float)i / (float)g_lineN;
        g_pos[r].m_fYaw = atan2f(dx, dz) * 57.2958f;
    }
    RaceTrackPosition(RIDERS, g_pos, (int)sizeof(g_pos[0]));
}

static void rideScenario(Stat& out, int frames) {
    out.init(frames);
    for (int i = 0; i < frames; ++i) {
        rideFrame(0.25f);
        int nq = 0, ns = 0; void *q, *s;
        uint64_t t0 = nowUs();
        Draw(0, &nq, &q, &ns, &s);
        out.add((double)(nowUs() - t0));
        g_lastNq = nq; g_lastNs = ns;
    }
    qsort(out.us, out.n, sizeof(double), cmp);
}

static void report(const char* name, Stat& s, double baseAvg) {
    double a = avg(s), p99 = pct(s,0.99);
    printf("%-30s %8.1f %8.1f %8.1f %9.1f", name, a, pct(s,0.50), p99, pct(s,1.0));
    if (baseAvg >= 0) {
        printf("  %+8.1f  (%.1f%% budget)", a - baseAvg, 100.0*(a-baseAvg)/BUDGET_US);
        // Map-ON scenario (baseline is reported with baseAvg=-1): track the worst
        // p99 so the gate can enforce the 480fps budget on the heavy map path.
        if (p99 > g_worstMapP99) g_worstMapP99 = p99;
    }
    printf("\n");
}

// Read the accumulated per-phase profile (µs total) and print per-rebuild avg.
static void reportProfile(const char* name) {
    if (!MapProfile) return;
    double b=0,r=0,m=0,ri=0; long long hits=0,miss=0;
    long long c = MapProfile(&b,&r,&m,&ri,&hits,&miss);
    if (c <= 0) return;
    printf("    %-26s bounds %6.1f  ribbon %6.1f  markers %6.1f  riders %6.1f   ribbon-cache: %lld hit / %lld miss\n",
        name, b/c, r/c, m/c, ri/c, hits, miss);
}

int main(int argc, char** argv) {
    const char* dll = (argc > 1) ? argv[1] : "mxbmrp3_test.dlo";
    QueryPerformanceFrequency(&g_freq);
    HMODULE h = LoadLibraryA(dll);
    if (!h) { printf("FAIL: LoadLibrary %lu\n", GetLastError()); return 2; }
    auto S = [&](const char* n){ return GetProcAddress(h, n); };
    auto Startup=(PFN_Startup)S("Startup"); auto Shutdown=(PFN_Shutdown)S("Shutdown");
    auto EventInit=(PFN_DS)S("EventInit"); auto RaceEvent=(PFN_DS)S("RaceEvent");
    auto RaceSession=(PFN_DS)S("RaceSession"); auto RaceAddEntry=(PFN_DS)S("RaceAddEntry");
    auto RaceClassification=(PFN_Class)S("RaceClassification");
    RaceTrackPosition=(PFN_TrackPos)S("RaceTrackPosition");
    auto TrackCenterline=(PFN_TrackCenter)S("TrackCenterline");
    Draw=(PFN_Draw)S("Draw");
    auto MapVisible=(PFN_MapI)S("MXBMRP3_Test_MapSetVisible");
    auto MapRotate=(PFN_MapI)S("MXBMRP3_Test_MapSetRotate");
    auto MapZoom=(PFN_MapI)S("MXBMRP3_Test_MapSetZoom");
    auto MapDetail=(PFN_MapI)S("MXBMRP3_Test_MapSetDetail");
    MapProfile=(PFN_MapProfile)S("MXBMRP3_Test_MapProfile");
    auto resetProf=[&](){ if(MapProfile){ double d; long long l; MapProfile(&d,&d,&d,&d,&l,&l);} };
    if (!Startup || !Draw || !RaceTrackPosition) { printf("FAIL: missing core exports\n"); return 2; }
    if (!MapVisible || !MapRotate || !MapZoom || !MapDetail) { printf("FAIL: missing map hooks (rebuild the DLL)\n"); return 2; }

    char savePath[] = "Z:\\tmp\\mxbperf\\";
    Startup(savePath);

    // Themed, like perf_driver -- see run_perf.sh's header. This driver measures the
    // MAP hot loop, the most expensive path the plugin has, so leaving it flat while
    // claiming both ran themed measured the cheap path and reported the expensive one.
    if (auto InstallTheme = (void(*)(const char*,float,float,int,int,int))GetProcAddress(h, "MXBMRP3_Test_InstallTheme")) {
        InstallTheme("perf", 3.0f, 1.0f, 1, 1, /*cardSprites=*/1);
        printf("scenario: THEMED (synthetic 9-slice, band + body card)\n");
    } else {
        printf("scenario: unthemed (MXBMRP3_Test_InstallTheme not exported)\n");
    }
    // The shipped defaults, which the test build turns off (see perf_driver.cpp).
    auto SetDropShadow = (void(*)(int))GetProcAddress(h, "MXBMRP3_Test_SetDropShadow");
    auto SetGlow = (void(*)(int,float,float))GetProcAddress(h, "MXBMRP3_Test_SetGlow");
    if (SetDropShadow && SetGlow) {
        SetDropShadow(1);
        SetGlow(1, 1.0f, 1.0f);
        printf("scenario: drop shadow + glow ON (the shipped defaults)\n");
    }

    // Long/complex circuit + full grid shared with perf_driver.cpp: ~2400 m over
    // ~950 short CURVE/STRAIGHT segments (hairpins, sweepers, esses), a heavier
    // superset of the real Farm14 capture (1669 m / 24 riders). Heading advances
    // only through curve segments (see perf_scenario.h / MapHud bounds), so this
    // is a genuine 2D track — no 1D collapse / NaN-cache artifact.
    SPluginsTrackSegment_t* segs=nullptr; float trackLen=0.0f;
    const int SEGS = buildPerfTrack(&segs, &trackLen);

    SPluginsBikeEvent_t ev{}; strcpy(ev.m_szRiderName,"Player"); strcpy(ev.m_szBikeName,"Test 450");
    strcpy(ev.m_szCategory,"MX1"); strcpy(ev.m_szTrackName,"PerfTrack"); ev.m_fTrackLength=trackLen; ev.m_iType=2;
    EventInit(&ev,(int)sizeof(ev));
    SPluginsRaceEvent_t re{}; re.m_iType=2; strcpy(re.m_szName,"PerfTrack"); strcpy(re.m_szTrackName,"PerfTrack"); re.m_fTrackLength=trackLen;
    if (RaceEvent) RaceEvent(&re,(int)sizeof(re));
    SPluginsRaceSession_t ss{}; ss.m_iSession=6; ss.m_iSessionState=16; ss.m_iSessionLength=480000; ss.m_iSessionNumLaps=2;
    if (RaceSession) RaceSession(&ss,(int)sizeof(ss));

    for (int i=0;i<RIDERS;++i){ SPluginsRaceAddEntry_t e{}; e.m_iRaceNum=i+1;
        snprintf(e.m_szName,100,"Rider %02d",i+1); strcpy(e.m_szBikeName,"Test 450"); strcpy(e.m_szBikeShortName,"T450");
        strcpy(e.m_szCategory,"MX1"); e.m_iNumberOfGears=5; e.m_iMaxRPM=13000; RaceAddEntry(&e,(int)sizeof(e)); }

    float raceData[4]={0.0f, trackLen*0.33f, trackLen*0.66f, 0.0f};
    if (TrackCenterline) TrackCenterline(SEGS,segs,raceData);

    struct { SPluginsRaceClassification_t hdr; SPluginsRaceClassificationEntry_t e[64]; } cls{};
    cls.hdr.m_iSession=6; cls.hdr.m_iSessionState=16; cls.hdr.m_iSessionTime=120000; cls.hdr.m_iNumEntries=RIDERS;
    for (int i=0;i<RIDERS;++i){ cls.e[i].m_iRaceNum=i+1; cls.e[i].m_iBestLap=90000+i*350; cls.e[i].m_iNumLaps=3; cls.e[i].m_iGap=i*450; }
    RaceClassification(&cls.hdr,(int)sizeof(cls.hdr),cls.e,(int)sizeof(cls.e[0]));

    g_pos=(SPluginsRaceTrackPosition_t*)calloc(RIDERS,sizeof(SPluginsRaceTrackPosition_t));
    for (int i=0;i<RIDERS;++i){ g_pos[i].m_iRaceNum=i+1; }

    const int FRAMES = 12000;

    printf("\n=== MXBMRP3 MAP HUD perf probe (50 riders, interleaved TrackPos+Draw, headless/Wine) ===\n");
    printf("Realistic hot loop: each frame mutates positions, fires RaceTrackPosition (dirties map), then Draw.\n");
    printf("%d frames per scenario. Delta column = Draw avg over the map-off baseline.\n\n", FRAMES);
    printf("%-30s %8s %8s %8s %9s  %9s\n","scenario (Draw us)","avg","p50","p99","max","vs map-off");
    printf("%-30s %8s %8s %8s %9s  %9s\n","------------------","---","---","---","---","----------");

    // Warmup so lazy first-frame allocations don't skew the first scenario.
    { Stat warm; runScenario(warm, 2000); free(warm.us); }

    // Baseline: map OFF (all other default-on HUDs still rebuild each frame).
    MapVisible(0);
    Stat off; runScenario(off, FRAMES);
    double baseAvg = avg(off);
    report("map OFF (baseline)", off, -1);

    // Map ON, default view (no rotate/zoom): ribbon-quad cache SHOULD hit every
    // frame; the residual cost is the per-rebuild bounds traversals + riders.
    // The zoom and rotate+zoom scenarios below measure the FLAT zoomed map;
    // the factory Tilt is 30 deg since 1.32, so pin it off here (the tilted
    // scenarios further down set their own).
    auto MapTilt = (PFN_MapI)S("MXBMRP3_Test_MapSetTilt");
    if (MapTilt) MapTilt(0);
    MapVisible(1); MapRotate(0); MapZoom(0); MapDetail(0);
    resetProf(); Stat def; runScenario(def, FRAMES);
    report("map ON, default (AUTO)", def, baseAvg); reportProfile("default");

    // Same, forced HIGH detail (1.0m subdivision) and LOW (4.0m) — only affects
    // the ribbon tessellation, which is cached in default view, so should ~match.
    MapDetail(1); resetProf(); Stat hi; runScenario(hi, FRAMES); report("map ON, default HIGH detail", hi, baseAvg); reportProfile("HIGH detail");
    MapDetail(2); resetProf(); Stat lo; runScenario(lo, FRAMES); report("map ON, default LOW detail", lo, baseAvg); reportProfile("LOW detail");
    MapDetail(0);

    // Rotate-to-player: the ribbon cache degrades to a pass-through (the key
    // changes every frame), so the whole centerline re-tessellates each rebuild.
    MapRotate(1); MapZoom(0);
    resetProf(); Stat rot; runScenario(rot, FRAMES);
    report("map ON, rotate-to-player", rot, baseAvg); reportProfile("rotate");
    MapRotate(0);

    // Zoom: same cache defeat, plus per-frame zoom-bounds recompute.
    MapZoom(1); MapRotate(0);
    resetProf(); Stat zoom; runScenario(zoom, FRAMES);
    report("map ON, zoom", zoom, baseAvg); reportProfile("zoom");

    // Zoom with the whole grid off the map: the off-track pointer's worst case, and
    // the only scenario in this driver that reaches it at all.
    g_offTrack = true;
    resetProf(); Stat zoomOff; runScenario(zoomOff, FRAMES);
    report("map ON, zoom, off-track", zoomOff, baseAvg); reportProfile("zoom off-track");
    g_offTrack = false;

    // Rotate + zoom together (worst case).
    MapRotate(1);
    resetProf(); Stat both; runScenario(both, FRAMES);
    report("map ON, rotate+zoom", both, baseAvg); reportProfile("rotate+zoom");

    // The tilted view (Map > Tilt at its most, zoomed only): every ribbon point also goes
    // through the tilt, and the cull reaches the farther ground the top of the
    // map shows. Zoom alone, then with rotate (the way it is meant to be used).
    if (MapTilt) {
        MapTilt(50); MapRotate(0);
        resetProf(); Stat tilt; runScenario(tilt, FRAMES);
        report("map ON, tilted zoom", tilt, baseAvg); reportProfile("tilted zoom");
        free(tilt.us);
        MapRotate(1);
        resetProf(); Stat tiltBoth; runScenario(tiltBoth, FRAMES);
        report("map ON, tilted rotate+zoom", tiltBoth, baseAvg); reportProfile("tilted rotate+zoom");
        free(tiltBoth.us);
        MapTilt(0);
    }
    MapRotate(0); MapZoom(0);

    // Detail-scale sweep in ROTATE mode (the cache-defeated path, where the
    // per-frame cost is proportional to the emitted quad count — the case the
    // 20-200% detail dial exists for). Adaptive ON. Also prints the map's quad
    // count per scale so the quads<->percentage mapping is visible.
    auto MapPct      = (PFN_MapI)S("MXBMRP3_Test_MapSetDetailPct");
    auto MapAdaptive = (PFN_MapI)S("MXBMRP3_Test_MapSetAdaptive");
    auto MapStats    = (PFN_MapQuadStats)S("MXBMRP3_Test_MapQuadStats");
    if (MapPct && MapAdaptive) {
        printf("\n--- detail-scale sweep (adaptive, rotate-to-player: per-frame cost ~ quad count) ---\n");
        MapRotate(1); MapAdaptive(1);
        const int PCTS[] = { 20, 60, 100, 160, 200 };
        for (int pct : PCTS) {
            MapPct(pct);
            resetProf(); Stat s; runScenario(s, FRAMES / 2);
            int quads = MapStats ? MapStats(nullptr, nullptr, nullptr) : -1;
            char name[48]; snprintf(name, sizeof(name), "rotate, detail %3d%% (%d quads)", pct, quads);
            report(name, s, baseAvg);
            free(s.us);
        }
        MapRotate(0); MapPct(100);
    }

    // Map > Trace on a long session: every rider tracked (Player + Tracked, the
    // most it draws), twelve laps each ridden first, then measured riding on.
    // Follow (rotate + zoom) rebuilds the trace every frame; the whole-track
    // rotate view draws the coarse copy. The game's own renderer then pays per
    // quad (about 0.94 us each, measured on the owner's PC: ARCHITECTURE.md,
    // Direct GL), which no headless run can see: the quads per frame are printed
    // with that estimate beside them.
    auto MapTrace  = (PFN_MapI)S("MXBMRP3_Test_MapSetTrace");
    auto TrackRider = (int (*)(const char*))S("MXBMRP3_Test_TrackRider");
    auto TraceStats = (int (*)(long long*, long long*, long long*, long long*, double*))S("MXBMRP3_Test_MapTraceStats");
    if (MapTrace && TrackRider && TraceStats && MapPct) {
        printf("\n--- Map > Trace, 50 riders tracked, after 12 laps each (riding the centreline) ---\n");
        buildRideLine(segs, SEGS, trackLen);
        for (int i = 0; i < RIDERS; ++i) { char n[16]; snprintf(n, sizeof(n), "Rider %02d", i + 1); TrackRider(n); }
        struct TraceCase { const char* name; int rotate, zoom, pct, trace; };
        const TraceCase CASES[] = {
            { "Follow, trace off",            1, 1,  50, 0 },
            { "Follow, Detail 50%",           1, 1,  50, 3 },
            { "Follow, Detail 200%",          1, 1, 200, 3 },
            { "whole track rotating, 50%",    1, 0,  50, 3 },
            { "whole track rotating, 200%",   1, 0, 200, 3 },
        };
        MapAdaptive(1);
        bool filled = false;
        for (const TraceCase& c : CASES) {
            MapRotate(c.rotate); MapZoom(c.zoom); MapPct(c.pct);
            if (c.trace != 0 && !filled) {
                MapTrace(c.trace);   // the tracked riders start empty (the Player records all along)
                const int fillFrames = (int)(12.0 * g_lineN / 4.0);
                for (int i = 0; i < fillFrames; ++i) {
                    rideFrame(4.0f);
                    if (i % 8 == 0) { int nq, ns; void *q, *st; Draw(0, &nq, &q, &ns, &st); }
                }
                filled = true;
            }
            Stat st; TraceStats(nullptr, nullptr, nullptr, nullptr, nullptr);
            rideScenario(st, FRAMES / 4);
            long long draws = 0, builds = 0, quads = 0, points = 0; double us = 0.0;
            const int held = TraceStats(&draws, &builds, &quads, &points, &us);
            report(c.name, st, baseAvg);
            if (draws > 0) {
                const double perFrame = (double)quads / (double)draws;
                printf("    trace: %.0f quads/frame (game renderer ~%.0f us), %.1f us/frame to build, %lld/%lld frames rebuilt, %d points held\n",
                       perFrame, perFrame * 0.94, us / (double)draws, builds, draws, held);
            }
            free(st.us);
        }
        MapTrace(0); MapRotate(0); MapZoom(0); MapPct(100);
    }

    printf("\nBudget = %.0f us/frame (480fps). Baseline map-off Draw avg = %.1f us.\n", BUDGET_US, baseAvg);
    printf("Worst map-ON Draw p99 across all scenarios = %.1f us (%.1f%% of the 480fps budget).\n",
        g_worstMapP99, 100.0*g_worstMapP99/BUDGET_US);
    // The engine must RENDER whatever we emit; that GPU/submit cost is separate
    // from the CPU build times above and not measured headlessly. Primitive count
    // is its proxy — this is the heaviest handoff (map @200% detail + all HUDs).
    printf("Heaviest handoff to engine (map 200%% + HUDs): %d quads, %d strings per frame.\n",
        g_lastNq, g_lastNs);
    printf("Machine-readable:\n");
    printf("MAPPERF off=%.1f default=%.1f rotate=%.1f zoom=%.1f both=%.1f mapdraw_p99_worst_us=%.1f\n",
        baseAvg, avg(def), avg(rot), avg(zoom), avg(both), g_worstMapP99);
    fflush(stdout);
    if (Shutdown) Shutdown();
    return 0;
}
