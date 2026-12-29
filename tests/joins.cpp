// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// A code mod for integration.py that only joins Groundwork, by the name of its folder, zz_joins; its DLL's file has another name.
// So the real version.dll shows that LoadPlugins calls gw_start and names a mod by its folder.
#include "../sdk/groundwork.h"
GW_EXPORT void gw_start(const GwApi* gw) {
    static const GwNeed none{};
    gw->join("zz_joins", &none, 0, nullptr);
}
