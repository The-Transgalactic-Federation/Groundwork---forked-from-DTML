// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.

// Groundwork: writes into the game's code while its threads run.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace gw {

// `now` over `was`, n bytes (at most 16), all or nothing: false = the code is as it was (also when it was not `was`).
// `inside`: a thread may stand between these bytes or come back to a place between them (they are two instructions, or a
// call of ours is taken out again): then they are written only with the other threads held and none of them there.
bool Swap(uint8_t* at, const uint8_t* was, const uint8_t* now, size_t n, bool inside);

} // namespace gw
