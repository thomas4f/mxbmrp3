// ============================================================================
// tests/integration/game_smoke.cpp
// GP Bikes / Kart Racing Pro smoke host: loads that game's test DLL
// (mxbmrp3_test_gpb.dlo / mxbmrp3_test_krp.dlo) and drives one short practice
// session through the game's OWN export table and struct layouts, the way the
// game does: Startup -> EventInit/RunInit -> RaceEvent/RaceAddEntry/RaceSession
// -> TrackCenterline -> a few hundred frames of RunTelemetry, RaceTrackPosition,
// RaceClassification, RaceLap and Draw -> RaceDeinit/EventDeinit -> Shutdown.
//
// Why this exists: every Wine gate drives the MX Bikes DLL through PluginHost,
// whose structs are MX Bikes'. GP Bikes and KRP were only ever COMPILED
// (check_game_configs.sh, -fsyntax-only), so a crash, a wrong struct size or a
// GAME_HAS_* path that misbehaves at run time reached players untested. This
// asserts the minimum a release needs from each: it loads, reports the right
// mod id, takes every callback without crashing, puts the riders it was given
// into /api/state, draws something, logs no element-size mismatch, and unloads.
// It does not check what the HUDs look like; that stays the in-game check.
//
// One source, built once per game by run_game_smoke.sh with -DSMOKE_GPB or
// -DSMOKE_KRP: the two games' headers each define SPluginQuad_t, so they can't
// share a TU.
//
//   wine game_smoke_gpb.exe mxbmrp3_test_gpb.dlo    (exit 0 = pass)
// ============================================================================
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

#if defined(SMOKE_GPB)
    #include "../../mxbmrp3/vendor/piboso/gpb_api.h"
    typedef SPluginsGPBBikeEvent_t               EventData;
    typedef SPluginsGPBBikeSession_t             RunSession;
    typedef SPluginsGPBBikeData_t                Telemetry;
    typedef SPluginsGPBRaceEvent_t               RaceEventData;
    typedef SPluginsGPBRaceAddEntry_t            AddEntry;
    typedef SPluginsGPBRaceSession_t             RaceSessionData;
    typedef SPluginsGPBRaceLap_t                 RaceLapData;
    typedef SPluginsGPBRaceClassification_t      Classification;
    typedef SPluginsGPBRaceClassificationEntry_t ClassEntry;
    typedef SPluginsGPBRaceTrackPosition_t       TrackPos;
    typedef SPluginsGPBTrackSegment_t            Segment;
    typedef void*                                CenterlineRaceData;
    #define SMOKE_DRIVER_NAME  m_szRiderName
    #define SMOKE_VEHICLE_NAME m_szBikeName
    #define SMOKE_ENTRY_VEHICLE m_szBikeName
    #define SMOKE_ENTRY_SHORT  m_szBikeShortName
    static const char* const kModId = "gpbikes";
#elif defined(SMOKE_KRP)
    #include "../../mxbmrp3/vendor/piboso/krp_api.h"
    typedef SPluginsKRPKartEvent_t               EventData;
    typedef SPluginsKRPKartSession_t             RunSession;
    typedef SPluginsKRPKartData_t                Telemetry;
    typedef SPluginsKRPRaceEvent_t               RaceEventData;
    typedef SPluginsKRPRaceAddEntry_t            AddEntry;
    typedef SPluginsKRPRaceSession_t             RaceSessionData;
    typedef SPluginsKRPRaceLap_t                 RaceLapData;
    typedef SPluginsKRPRaceClassification_t      Classification;
    typedef SPluginsKRPRaceClassificationEntry_t ClassEntry;
    typedef SPluginsKRPRaceTrackPosition_t       TrackPos;
    typedef SPluginsKRPTrackSegment_t            Segment;
    typedef float*                               CenterlineRaceData;
    #define SMOKE_DRIVER_NAME  m_szDriverName
    #define SMOKE_VEHICLE_NAME m_szKartName
    #define SMOKE_ENTRY_VEHICLE m_szKartName
    #define SMOKE_ENTRY_SHORT  m_szKartShortName
    static const char* const kModId = "krp";
#else
    #error "build with -DSMOKE_GPB or -DSMOKE_KRP"
#endif

typedef char* (*PFN_GetModID)();
typedef int   (*PFN_Startup)(char*);
typedef void  (*PFN_Void)();
typedef void  (*PFN_Data)(void*, int);
typedef void  (*PFN_Telemetry)(void*, int, float, float);
typedef int   (*PFN_DrawInit)(int*, char**, int*, char**);
typedef void  (*PFN_Draw)(int, int*, void**, int*, void**);
typedef void  (*PFN_Centerline)(int, Segment*, CenterlineRaceData);
typedef void  (*PFN_Classification)(void*, int, void*, int);
typedef void  (*PFN_TrackPosition)(int, void*, int);
typedef const char* (*PFN_Snapshot)();

static int g_failures = 0;
static void check(bool ok, const char* what) {
    printf("  %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++g_failures;
}

template <class T> static T sym(HMODULE h, const char* name) {
    return reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(h, name)));
}

static const int kRiders = 12;
static const float kTrackLength = 3200.0f;
static const char* const kTrackName = "Smoke Test Circuit";

// Wine maps Z: to the unix root; run_game_smoke.sh empties this dir first.
static char g_savePath[] = "Z:\\tmp\\mxbsmoke\\";
static const char* const kLogPath = "Z:\\tmp\\mxbsmoke\\mxbmrp3\\mxbmrp3_log.txt";

int main(int argc, char** argv) {
    const char* dll = (argc > 1) ? argv[1] : "mxbmrp3_test_gpb.dlo";
    printf("[smoke] %s via %s\n", kModId, dll);

    HMODULE h = LoadLibraryA(dll);
    if (!h) { printf("  FAIL: LoadLibrary error %lu\n", GetLastError()); return 1; }

    auto GetModID        = sym<PFN_GetModID>(h, "GetModID");
    auto Startup         = sym<PFN_Startup>(h, "Startup");
    auto Shutdown        = sym<PFN_Void>(h, "Shutdown");
    auto EventInit       = sym<PFN_Data>(h, "EventInit");
    auto EventDeinit     = sym<PFN_Void>(h, "EventDeinit");
    auto RunInit         = sym<PFN_Data>(h, "RunInit");
    auto RunStart        = sym<PFN_Void>(h, "RunStart");
    auto RunStop         = sym<PFN_Void>(h, "RunStop");
    auto RunDeinit       = sym<PFN_Void>(h, "RunDeinit");
    auto RunTelemetry    = sym<PFN_Telemetry>(h, "RunTelemetry");
    auto DrawInit        = sym<PFN_DrawInit>(h, "DrawInit");
    auto Draw            = sym<PFN_Draw>(h, "Draw");
    auto TrackCenterline = sym<PFN_Centerline>(h, "TrackCenterline");
    auto RaceEvent       = sym<PFN_Data>(h, "RaceEvent");
    auto RaceDeinit      = sym<PFN_Void>(h, "RaceDeinit");
    auto RaceAddEntry    = sym<PFN_Data>(h, "RaceAddEntry");
    auto RaceSession     = sym<PFN_Data>(h, "RaceSession");
    auto RaceLap         = sym<PFN_Data>(h, "RaceLap");
    auto RaceClassif     = sym<PFN_Classification>(h, "RaceClassification");
    auto RaceTrackPos    = sym<PFN_TrackPosition>(h, "RaceTrackPosition");
    auto Snapshot        = sym<PFN_Snapshot>(h, "MXBMRP3_Test_Snapshot");

    const bool haveAll = GetModID && Startup && Shutdown && EventInit && EventDeinit
        && RunInit && RunStart && RunStop && RunDeinit && RunTelemetry && DrawInit
        && Draw && TrackCenterline && RaceEvent && RaceDeinit && RaceAddEntry
        && RaceSession && RaceLap && RaceClassif && RaceTrackPos && Snapshot;
    check(haveAll, "every game export and the snapshot hook resolve");
    if (!haveAll) return 1;

    check(std::strcmp(GetModID(), kModId) == 0, "GetModID names this game");
    Startup(g_savePath);

    int nSprites = 0, nFonts = 0; char* sprites = nullptr; char* fonts = nullptr;
    DrawInit(&nSprites, &sprites, &nFonts, &fonts);
    // Fonts are found in the installer's plugins folder, which no headless run
    // has, so zero is the right answer here (smoke_test.cpp asserts the same).
    check(nSprites >= 0 && nFonts >= 0, "DrawInit returns sane counts");

    EventData ev = {};
    std::snprintf(ev.SMOKE_DRIVER_NAME, sizeof(ev.SMOKE_DRIVER_NAME), "Smoke Rider 1");
    std::snprintf(ev.SMOKE_VEHICLE_NAME, sizeof(ev.SMOKE_VEHICLE_NAME), "Smoke Vehicle");
    std::snprintf(ev.m_szTrackName, sizeof(ev.m_szTrackName), "%s", kTrackName);
    std::snprintf(ev.m_szCategory, sizeof(ev.m_szCategory), "Smoke");
    ev.m_iNumberOfGears = 6;
    ev.m_iMaxRPM = 14000;
    ev.m_iLimiter = 13500;
    ev.m_iShiftRPM = 13000;
    ev.m_fMaxFuel = 20.0f;
    ev.m_fTrackLength = kTrackLength;
    ev.m_iType = 2;                               // race event
    EventInit(&ev, sizeof(ev));

    RunSession rs = {};
    rs.m_iSession = 1;                            // practice
    RunInit(&rs, sizeof(rs));

    RaceEventData re = {};
    re.m_iType = 2;
    std::snprintf(re.m_szName, sizeof(re.m_szName), "Smoke Event");
    std::snprintf(re.m_szTrackName, sizeof(re.m_szTrackName), "%s", kTrackName);
    re.m_fTrackLength = kTrackLength;
    RaceEvent(&re, sizeof(re));

    for (int i = 0; i < kRiders; ++i) {
        AddEntry e = {};
        e.m_iRaceNum = i + 1;
        std::snprintf(e.m_szName, sizeof(e.m_szName), "Smoke Rider %d", i + 1);
        std::snprintf(e.SMOKE_ENTRY_VEHICLE, sizeof(e.SMOKE_ENTRY_VEHICLE), "Smoke Vehicle");
        std::snprintf(e.SMOKE_ENTRY_SHORT, sizeof(e.SMOKE_ENTRY_SHORT), "SMK");
        std::snprintf(e.m_szCategory, sizeof(e.m_szCategory), "Smoke");
        e.m_iNumberOfGears = 6;
        e.m_iMaxRPM = 14000;
        RaceAddEntry(&e, sizeof(e));
    }

    RaceSessionData sess = {};
    sess.m_iSession = 1;                          // practice
    sess.m_iSessionState = 16;                    // in progress
    sess.m_iSessionLength = 10 * 60 * 1000;
    RaceSession(&sess, sizeof(sess));

    // A rectangle of four straights and four quarter curves: enough for the map's
    // ribbon builder to run, not a real track.
    Segment segs[8] = {};
    const float straight = 600.0f, radius = 150.0f;
    float x = 0.0f, y = 0.0f, angle = 0.0f;
    for (int i = 0; i < 8; ++i) {
        Segment& s = segs[i];
        s.m_afStart[0] = x;
        s.m_afStart[1] = y;
        s.m_fAngle = angle;
        const float rad = angle * 3.14159265f / 180.0f;
        if (i % 2 == 0) {
            s.m_iType = 0;
            s.m_fLength = straight;
            x += std::sin(rad) * straight;
            y += std::cos(rad) * straight;
        } else {
            s.m_iType = 1;
            s.m_fRadius = radius;
            s.m_fLength = radius * 3.14159265f / 2.0f;
            angle += 90.0f;
        }
    }
    float centerlineRace[4] = {};
    TrackCenterline(8, segs, reinterpret_cast<CenterlineRaceData>(centerlineRace));

    RunStart();

    int framesWithQuads = 0, framesWithText = 0;
    const int kFrames = 600;                      // ~10 s of game time at 60 Hz
    for (int f = 0; f < kFrames; ++f) {
        const float t = f / 60.0f;

        Telemetry tel = {};
        tel.m_iRPM = 9000 + (f % 60) * 50;
        tel.m_iGear = 3;
        tel.m_fFuel = 18.0f;
        tel.m_fSpeedometer = 45.0f;
        tel.m_aafRot[0][0] = tel.m_aafRot[1][1] = tel.m_aafRot[2][2] = 1.0f;
        RunTelemetry(&tel, sizeof(tel), t, std::fmod(t * 45.0f / kTrackLength, 1.0f));

        TrackPos pos[kRiders] = {};
        for (int i = 0; i < kRiders; ++i) {
            pos[i].m_iRaceNum = i + 1;
            pos[i].m_fTrackPos = std::fmod(0.9f - i * 0.03f + t * 0.01f, 1.0f);
            pos[i].m_fPosX = pos[i].m_fTrackPos * straight;
        }
        RaceTrackPos(kRiders, pos, sizeof(TrackPos));

        if (f % 30 == 0) {
            Classification c = {};
            c.m_iSession = 1;
            c.m_iSessionState = 16;
            c.m_iSessionTime = static_cast<int>(t * 1000.0f);
            c.m_iNumEntries = kRiders;
            ClassEntry entries[kRiders] = {};
            for (int i = 0; i < kRiders; ++i) {
                entries[i].m_iRaceNum = i + 1;
                entries[i].m_iNumLaps = f >= 300 ? 1 : 0;
                entries[i].m_iBestLap = f >= 300 ? 95000 + i * 400 : 0;
                entries[i].m_iGap = f >= 300 ? i * 400 : 0;
            }
            RaceClassif(&c, sizeof(c), entries, sizeof(ClassEntry));
        }
        if (f == 300) {
            for (int i = 0; i < kRiders; ++i) {
                RaceLapData lap = {};
                lap.m_iSession = 1;
                lap.m_iRaceNum = i + 1;
                lap.m_iLapNum = 0;
                lap.m_iLapTime = 95000 + i * 400;
                lap.m_iBest = i == 0 ? 2 : 1;
                RaceLap(&lap, sizeof(lap));
            }
        }

        int nq = 0, ns = 0; void* q = nullptr; void* s = nullptr;
        Draw(0, &nq, &q, &ns, &s);
        if (nq > 0 && q) ++framesWithQuads;
        if (ns > 0 && s) ++framesWithText;
    }
    check(framesWithQuads > kFrames / 2, "Draw returns quads on track");
    check(framesWithText > kFrames / 2, "Draw returns text on track");

    const char* snap = Snapshot();
    check(snap && std::strstr(snap, kTrackName), "/api/state names the track");
    check(snap && std::strstr(snap, "Smoke Rider 12"), "/api/state lists the last rider added");

    RunStop();
    RunDeinit();
    RaceDeinit();
    EventDeinit();
    Shutdown();
    check(FreeLibrary(h) != 0, "the DLL unloads");

    // The size guards in the API TU log and drop a mis-sized array; a smoke run
    // built from the game's own header must never trip them.
    bool sawLog = false, sizeMismatch = false;
    if (FILE* lf = std::fopen(kLogPath, "rb")) {
        sawLog = true;
        char line[1024];
        while (std::fgets(line, sizeof(line), lf)) {
            if (std::strstr(line, "element size") || std::strstr(line, "size mismatch")) {
                printf("    log: %s", line);
                sizeMismatch = true;
            }
        }
        std::fclose(lf);
    }
    check(sawLog, "the plugin wrote its log");
    check(!sizeMismatch, "no struct-size mismatch in the log");

    printf("[smoke] %s: %s\n", kModId, g_failures == 0 ? "PASS" : "FAIL");
    return g_failures == 0 ? 0 : 1;
}
