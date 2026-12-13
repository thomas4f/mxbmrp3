// ============================================================================
// core/test_hooks_html_ui.cpp
// The MXBMRP3_Test_* export that stands a fake HTML-UI in for the real module
// (html_ui_test): the harness passes its own table of the published API, the
// bridge connects to it as if GetModuleHandle had found mxb_htmlui.dlo, and
// the test drives the callback the bridge registered.
//
// Same rules as core/test_hooks.cpp: the whole file is gated on
// MXBMRP3_TEST_BUILD and mxbmrp3/CMakeLists.txt removes it from every shipping
// target's source list, so this export cannot exist in a released DLL.
// ============================================================================
#include "../game/game_config.h"

#if defined(MXBMRP3_TEST_BUILD)

#include "html_ui_bridge.h"

extern "C" {

// Connect to `api` (an HtmlUiBridge::Api the caller keeps alive); nullptr
// unregisters and forgets it.
__declspec(dllexport) void MXBMRP3_Test_HtmlUiAttach(const void* api) {
    HtmlUiBridge::attachForTest(static_cast<const HtmlUiBridge::Api*>(api));
}

}  // extern "C"

#endif  // MXBMRP3_TEST_BUILD
